"""List debug probes and select one on purpose.

A probe serial says which XDS110 to talk to. It does not say which board is behind it: an external
probe can be moved between boards, and many LaunchPad kits share one USB identity. The board is checked
separately (target.check_identity) before any write.

Rules: with a serial given, that serial must be on USB, and every later operation uses it. With none
given, exactly one probe is selected as the only probe; two or more stop before any target access.
Enumeration order never picks a probe.
"""
import os
import re
import subprocess
import sys
from pathlib import Path

import toolfind
from core import ROOT, stop

SERIAL = re.compile(r"^[A-Za-z0-9._-]{1,32}$")


# A hung XDS110 keeps its hub power through a port cycle on the bench's hubs; only the cable pull recovered it.
HUNG_NEXT = ("if CCStudio, UniFlash or another debugger is open, close it and run `frl detect` again; if none holds the probe, "
             "unplug that board's USB cable for 10 s; do not cycle the hub port (it does not cut power)")
UNSURE_NEXT = ("close other debuggers or wait for the other run, then run `frl detect` again; do not unplug a board another "
               "session may be using")


def list_probes():
    """[{serial, name, via}] for the XDS110 probes on USB that can be named; a hung one is left out (see scan)."""
    return scan()[0]


def hung_names(hung):
    """What was seen: the serials that are not answering, and those that may only be in use."""
    sure, maybe, n = ", ".join(hung["serials"]), hung.get("maybe") or [], hung["count"]
    if not maybe:
        return sure or "serial unknown"
    names, others = ", ".join(maybe), len(maybe) - n
    if sure or others <= 0:
        unsure = f"{names} may be in use or not answering"
    else:
        unsure = (f"{'one' if n == 1 else n} of {names} {'is' if n == 1 else 'are'} not answering; "
                  f"{'the other' if others == 1 else 'the others'} may be in use")
    return f"{sure}; {unsure}" if sure else unsure


def hung_next(hung):
    """The replug line, unless no serial can be named for certain."""
    return UNSURE_NEXT if hung.get("maybe") and not hung["serials"] else HUNG_NEXT


def held_by_another_run(serial):
    """True when another process's frl run holds this probe's lock. Reads the owner record only: trying the lock itself
    could refuse that probe to a run that asks for it at the same moment."""
    if os.environ.get("FRL_LOCK_HELD") == serial:
        return False
    try:
        from lock import read_owner
        pid = int(read_owner(serial)["pid"])
    except (ImportError, OSError, KeyError, TypeError, ValueError):
        return False
    if pid == os.getpid():
        return False
    if os.name == "nt":   # signal 0 is not a liveness test on Windows
        return True
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except OSError:
        pass
    return True


def scan():
    """(probes, {"count", "serials", "maybe"}): xdsdfu when present, else the OS USB list. "count" is how many live reads
    gave a blank or <<Unknown>> serial. The OS-list serials the live read lacks are then either "serials" (not answering:
    no more of them than "count", and no other frl run holds them) or "maybe" (cannot tell, since xdsdfu also skips a probe
    a debugger holds open); a "maybe" probe stays in probes."""
    hung = {"count": 0, "serials": [], "maybe": []}
    unread = []
    x = toolfind.find("xdsdfu", required=False)
    if x:
        try:
            out = subprocess.run([x["exe"], "-e"], capture_output=True, text=True, timeout=30).stdout
        except (OSError, subprocess.TimeoutExpired):
            out = ""
        probes, name = [], ""
        for line in out.splitlines():
            m = re.match(r"\s*Device Name:\s*(.+)", line)
            if m:
                name = m.group(1).strip()
            m = re.match(r"\s*Serial Num:(.*)", line)
            if m and (not m.group(1).strip() or m.group(1).strip().startswith("<<")):
                hung["count"] += 1
            elif m:
                m = re.match(r"\s*(\S+)", m.group(1))
                probes.append({"serial": m.group(1), "name": name or "XDS110", "via": "xdsdfu"})
    else:
        probes = []
    # xdsdfu skips a probe another debugger holds open at that moment (seen 2026-11-08: 7 of 10 listed, then 12 of 12), so the
    # OS list is merged in rather than used only as a fallback. The two agree on serials; xdsdfu's names are kept.
    sys.path.insert(0, str(ROOT / "tools" / "benchmark"))
    try:
        import detect
        # FRL_USB_LIST=off: the tests' fake bench. Without it a test run sees the real probes on this computer too.
        devs = [] if os.environ.get("FRL_USB_LIST") == "off" else detect.usb_devices()
    except (ImportError, OSError, subprocess.SubprocessError, ValueError):   # no wider: a NameError here hid the whole OS list
        devs = []
    seen = {p["serial"] for p in probes}
    for d in devs:
        if str(d.get("vid", "")).lower() == "0451" and str(d.get("pid", "")).lower() in ("bef3", "bef4") and d.get("serial") and d["serial"] not in seen:
            seen.add(d["serial"])
            unread.append({"serial": d["serial"], "name": d.get("name") or "XDS110", "via": "usb"})
    # the OS list is cached and still shows a hung probe, so while one reads blank it is no proof of health
    if hung["count"] and len(unread) <= hung["count"]:
        hung["serials"] = [p["serial"] for p in unread if not held_by_another_run(p["serial"])]
    if hung["count"]:
        hung["maybe"] = [p["serial"] for p in unread if p["serial"] not in hung["serials"]]
    probes += [p for p in unread if p["serial"] not in hung["serials"]]
    return probes, hung


def check_answering(serial, **data):
    """Call before reporting a failed attach or read. Stops with the replug line when this probe is certainly not
    answering; data is the failed tool's output, kept in the Stop. Otherwise returns a note for the caller's message:
    "" , or what was seen when a probe reads blank and this one cannot be ruled in or out."""
    live, hung = scan()
    if not hung["count"] or serial in {p["serial"] for p in live if p["via"] == "xdsdfu"}:
        return ""
    if serial in hung["serials"]:
        stop("failed", "FRL-E006", f"probe {serial} is not answering (its serial reads blank)", HUNG_NEXT, **data)
    return f" (a debug probe is not answering: {hung_names(hung)})"


def lab_probe(board):
    """The bench's own probe for this board (git-ignored tools/benchmark/settings.local.json "lab_probes"), or None.
    Nothing on anyone else's machine."""
    try:
        import json
        d = json.loads((ROOT / "tools" / "benchmark" / "settings.local.json").read_text(encoding="utf-8"))
        return (d.get("lab_probes") or {}).get(board) or None
    except (OSError, ValueError, AttributeError):
        return None


def last_backup_probe(board):
    """The probe serial in the newest backup folder name of this board (<board>-<serial>-YYYYMMDD-HHMMSS), or None."""
    try:
        from core import data_dir
        names = sorted(p.parent.name for p in (data_dir() / "backups").glob(f"{board}-*-*/backup.json"))
    except OSError:
        return None
    m = re.match(re.escape(board) + r"-(.+)-\d{8}-\d{6}$", names[-1]) if names else None
    return m.group(1) if m else None


def select(requested=None, probes=None, board=None):
    """The serial to use, or a Stop. Never chooses by order. With no serial named and several probes on USB, the board's
    own configured bench probe is used when it is on USB (the chip check that follows still decides whether it is the
    right board); otherwise the stop names the probe the board's last backup used."""
    if requested is not None and not SERIAL.match(requested):
        stop("refused", "FRL-E070", f"probe serial {requested!r} has characters a serial number never has",
             "copy the serial exactly from `frl detect`")
    hung = {"count": 0, "serials": [], "maybe": []}
    if probes is None:
        probes, hung = scan()
    serials = sorted({p["serial"] for p in probes if p["serial"]})
    if requested:
        if requested not in serials and requested in hung["serials"]:
            stop("failed", "FRL-E006", f"probe {requested} is not answering (its serial reads blank)", HUNG_NEXT, probes=probes)
        if requested not in serials:
            seen = f"; not answering: {hung_names(hung)}" if hung["count"] else ""
            stop("refused", "FRL-E003", f"probe {requested} is not on USB (found: {', '.join(serials) or 'none'}{seen})",
                 "check the USB cable is a data cable and the board's power LED is on, then run `frl detect`",
                 probes=probes)
        return requested
    if not serials and hung["count"]:
        stop("failed", "FRL-E006", f"a debug probe is not answering ({hung_names(hung)})", hung_next(hung), probes=probes)
    if not serials:
        stop("refused", "FRL-E001", "no XDS110 debug probe found on USB",
             "plug the board in with a data cable (a charge-only cable powers the board but hides it), "
             "straight into the computer rather than a hub, then run `frl detect`", probes=probes)
    if len(serials) + hung["count"] > 1:
        mine = lab_probe(board) if board else None
        if mine in serials:
            return mine
        seen = last_backup_probe(board) if board else None
        tip = f" The last backup of {board} used probe {seen}{'' if seen in serials else ' (not on USB now)'}." if seen else ""
        total = len(serials) + (0 if hung["maybe"] else hung["count"])   # a "maybe" serial is already listed
        stop("refused", "FRL-E002", f"{total} probes on USB: {', '.join(serials)}" +
             (f"; not answering: {hung_names(hung)}" if hung["count"] else ""),
             "name one with --probe <serial>. To find which is which, unplug one board and run `frl detect` again." + tip,
             probes=probes)
    return serials[0]
