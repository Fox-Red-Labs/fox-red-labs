#!/usr/bin/env python3
"""Hands-free recovery ladder for a board behind an XDS110: run the safe rungs in order, stop at the first that helps,
and say which rung worked or exactly what the evidence shows.

  python3 tools/frl/recover_ladder.py --serial <probe serial> [--dry-run] [--no-cycle] [--logdir DIR]

Rungs (cheapest and safest first):
  1 enumerate  the probe is on the USB bus (ioreg) and on a hub port (uhubctl); no probe means no USB, not a target problem
  2 jtag-scan  dbgjtag IR/DR path-length test through the probe. "stuck-at-zero" = nothing drives TDO = the target has no power
               or its debug logic is held in reset; "passed" = the target answers and the fault is higher up (core, boot state)
  3 reset-line xds110reset assert / hold / deassert (the reset line through the probe), then scan again
  4 port-cycle uhubctl off/on of the one hub port whose device is this probe serial (never a neighbor), then scan again.
               Skipped with --no-cycle, and on a port data/recovery.json marks power_cut "no". Read docs/research/g3519-lockup-2026-12-20.md first: a cycle can leave the debug port
               silent until the reset line is held for one connect, which rung 3 does.
Nothing is written to the target. Verdicts: UP (a scan passes), NO-TARGET-POWER (scan stuck-at-zero after every rung),
NO-PROBE (probe not on the bus), PROBE-OK-TARGET-SILENT (other).
"""
import argparse, json, os, pathlib, re, shutil, subprocess, sys, tempfile, time

CCS = "/Applications/ti/ccs2101/ccs/ccs_base/common/uscif"
DBGJTAG = CCS + "/dbgjtag"
XDS110RESET = "/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset"
UHUBCTL = "/opt/homebrew/bin/uhubctl"
RECOVERY = pathlib.Path(__file__).resolve().parents[2] / "data" / "recovery.json"
SETTINGS = pathlib.Path(__file__).resolve().parents[1] / "benchmark" / "settings.local.json"   # git-ignored; "lab_probes"

DAT = """# config version=3.5
$ sepk
  pod_drvr=libjioxds110.dylib
  pod_port=1
  pod_serial={serial}
  pod_supply=0
  pod_voltage_selection=0
  pod_voltage=0
$ /
$ product
  title="Texas Instruments XDS110 USB"
  alias=TI_XDS110_USB
  name=XDS110
$ /
$ uscif
  tdoedge=FALL
  tclk_program=DEFAULT
  tclk_frequency=5.5MHz
  jtag_isolate=enable
$ /
"""


# ---- pure logic (tests in tools/tests/test_recover_ladder.py) ----
def find_port(uhubctl_text, serial):
    """(hub location, port number) of the hub port whose device has this serial, or None."""
    hub = None
    for line in uhubctl_text.splitlines():
        m = re.match(r"Current status for hub (\S+) ", line)
        if m:
            hub = m.group(1)
            continue
        m = re.match(r"\s*Port (\d+): \w+ .*\b" + re.escape(serial) + r"\]?\s*$", line)
        if m and hub:
            return hub, int(m.group(1))
    return None


def classify_scan(text):
    """'stuck-at-zero', 'passed' or 'unknown' from dbgjtag -S pathlength output."""
    if "stuck-at-zero" in text:
        return "stuck-at-zero"
    if "stuck-at-one" in text:
        return "stuck-at-one"
    if "instruction path-length succeeded" in text and "failed" not in text:
        return "passed"
    return "unknown"


def verdict(probe_seen, scans):
    """scans: list of (rung, classification). Verdict string for the ladder."""
    if not probe_seen:
        return "NO-PROBE"
    if any(c == "passed" for _, c in scans):
        return "UP"
    if scans and all(c == "stuck-at-zero" for _, c in scans):
        return "NO-TARGET-POWER"
    return "PROBE-OK-TARGET-SILENT"


NEXT = {
    "UP": "run the board's start script (for the AM275 EVM: am275-evm/tools/noboot_start.sh <serial>, J22 empty).",
    "NO-TARGET-POWER": "hands: power-cycle the board's own supply (unplug and replug its power input, not the probe's USB cable). Software cannot reach it: JTAG stuck-at-zero after the reset line and a port cycle.",
    "NO-PROBE": "hands: the probe is not on the USB bus. Check its cable and the board's power; for a board whose probe is powered by the board, power the board.",
    "PROBE-OK-TARGET-SILENT": "read the scan logs; try a lower TCLK and the board's start script.",
}


# ---- what the record says about a port (tools/tests/test_port_cycle.py) ----
def port_entries(data):
    """Every hub port record as (location, port, entry); an entry's own location beats its hub's."""
    return [(p.get("location") or h.get("location"), p["port"], p) for h in data.get("hubs", []) for p in h["ports"]]


def newest(rows):
    return max(enumerate(rows), key=lambda r: (r[1][2].get("date") or "", r[0]))[1] if rows else None   # ties: the later row wins


def board_port(data, board):
    """(location, port) of the newest record of the board's own port, or None. An "upstream" record is a port that
    feeds a sub-hub with several probes: it is never a board's port."""
    r = newest([e for e in port_entries(data) if e[2].get("board") == board and not e[2].get("upstream")])
    return (r[0], r[1]) if r else None


def may_power_cycle(board_or_location, state=None):
    """(allowed, reason). board_or_location: a board id, "<location>:<port>" or (location, port).
    state: the recovery.json contents or its path (default: this repo's)."""
    try:
        data = state if isinstance(state, dict) else json.loads(pathlib.Path(state or RECOVERY).read_text(encoding="utf-8"))
        if isinstance(board_or_location, str) and ":" not in board_or_location:
            where = board_port(data, board_or_location)
        else:
            loc, port = board_or_location.rsplit(":", 1) if isinstance(board_or_location, str) else board_or_location
            where = (loc, int(port))
        rows = [e for e in port_entries(data) if (e[0], e[1]) == where]
        if where and any(e[2].get("upstream") for e in rows):
            return False, "hub %s port %s feeds a hub with several probes (data/recovery.json), so a cycle drops them all" % where
        if where and not rows:   # macOS renumbers the bus (0-1.4.4, 20-1.4.4): a "keeps power" record still counts
            tail = lambda loc: str(loc).split("-", 1)[-1]
            rows = [e for e in port_entries(data) if (tail(e[0]), e[1]) == (tail(where[0]), where[1])]
        # "unknown" is "not measured": it never overrides an earlier measurement of the same port
        r = newest([e for e in rows if e[2]["power_cut"] in ("yes", "no")]) or newest(rows)
        word = r[2]["power_cut"] if r else None
    except (OSError, ValueError, KeyError, TypeError) as e:
        return False, "cannot read the port record in data/recovery.json (%s), so nothing shows a cycle is safe" % type(e).__name__
    if word == "no":
        return False, ("hub %s port %s keeps power (data/recovery.json, %s): a hung probe or chip cannot be reset by a cycle, "
                       "and the cycle can take a half-alive probe off USB. Pull the cable." % (where[0], where[1], r[2].get("date") or "date not recorded"))
    return True, "no record for this port" if word is None else "recorded power_cut: %s" % word


def port_device(uhubctl_text, location, port):
    """What uhubctl lists on this port: the text inside [..], "" for none, None when the port is not listed."""
    hub = None
    for line in uhubctl_text.splitlines():
        m = re.match(r"Current status for hub (\S+) ", line)
        if m:
            hub = m.group(1)
            continue
        m = re.match(r"\s*Port %d:[^\[]*(?:\[(.*)\])?" % port, line)
        if m and hub == location:
            return (m.group(1) or "").strip()
    return None


def live_check(uhubctl_text, location, port, serial=None, others=None):
    """(refusal or None, what was seen) for a cycle of this port, from the live listing. Refuses only on what it can
    see: a hub, another board's probe, or this board's probe elsewhere. A nameless or empty port passes: that is how
    a hung or dropped probe looks. serial: this board's probe; others: {serial: board} of the bench's other probes."""
    dev = port_device(uhubctl_text, location, port)
    seen = "uhubctl lists on hub %s port %s: %s" % (location, port, "not listed" if dev is None else "[%s]" % dev)
    seen = re.sub(r"\b(?=[0-9A-Z]*\d)[0-9A-Z]{8,}\b", "<probe serial>", seen)
    child = re.search(r"^Current status for hub %s\.%d " % (re.escape(location), port), uhubctl_text, re.M)
    if child or re.search(r"\b\d+ ports\b", dev or ""):
        return "that port feeds a hub, so a cycle drops every probe behind it", seen
    for s, b in (others or {}).items():
        if s != serial and s in (dev or ""):
            return "that port holds the probe of %s" % b, seen
    if serial and serial not in (dev or ""):
        at = find_port(uhubctl_text, serial)
        if at:
            return "this board's probe is on hub %s port %s, so the record is stale" % at, seen
        if re.sub(r"[0-9a-f]{4}:[0-9a-f]{4}|<<unknown>>", "", dev or "", flags=re.I).strip():
            return "that port holds a device that is not this board's probe", seen
    return None, seen


def lab_probes():
    """{board: probe serial} of this bench, {} where the settings file is absent."""
    try:
        return dict(json.loads(SETTINGS.read_text(encoding="utf-8")).get("lab_probes") or {})
    except (OSError, ValueError, TypeError, AttributeError):
        return {}


def port_cycle(board=None, location=None, port=None, seconds=6, force=False, dry=False, state=None, run=None):
    """The one way to cycle a hub port (frl port-cycle). Exit status: 0 done, 1 uhubctl failed, 2 refused."""
    if (location is None) != (port is None) or (board is None) == (location is None):
        print("refused: give --board <id>, or --location <hub> with --port <n>")
        return 2
    if board:
        try:
            data = state if isinstance(state, dict) else json.loads(pathlib.Path(state or RECOVERY).read_text(encoding="utf-8"))
            where = board_port(data, board)
            holder = newest([e for e in port_entries(data) if (e[0], e[1]) == where])
        except (OSError, ValueError, KeyError) as e:
            print("refused: cannot read data/recovery.json (%s)" % type(e).__name__)
            return 2
        if not where:
            print("refused: no hub port is recorded for %s; give --location and --port as uhubctl lists them" % board)
            return 2
        if holder[2].get("board") != board:   # the port was reused since: a cycle would reset the other board
            print("refused: hub %s port %s was last recorded with %s, not %s; give --location and --port" % (*where, holder[2].get("board"), board))
            return 2
        location, port = where
    ok, why = may_power_cycle((location, port), state)
    if not ok and not force:
        print("refused: " + why + " (--force overrides this refusal)")
        return 2
    run = run or subprocess.run   # resolved here so a test that patches subprocess.run is obeyed
    exe = shutil.which("uhubctl") or UHUBCTL
    cmd = [exe, "-l", location, "-p", str(port), "-a", "cycle", "-d", str(seconds)]
    print(("forced past: " if not ok else "") + why)
    try:
        listing = run([exe], capture_output=True, text=True, timeout=30).stdout or ""   # read-only
    except (OSError, subprocess.TimeoutExpired) as e:
        listing = ""
        print("uhubctl could not list the ports (%s)" % type(e).__name__)
    if port_device(listing, location, int(port)) is None:   # no listing, or the port is not in it: nothing was checked
        if not force:
            print("refused: uhubctl does not list hub %s port %s, so what a cycle would drop is not known; run uhubctl and "
                  "give the location and port as it prints them (--force overrides this refusal)" % (location, port))
            return 2
        print("forced past: hub %s port %s is not in the uhubctl listing, so what is on it was not checked" % (location, port))
    probes = lab_probes()
    no, seen = live_check(listing, location, int(port), probes.get(board),
                          {s: b for b, s in probes.items() if board and b != board})
    print(seen)
    if no and not force:
        print("refused: " + no + ("; give --location and --port as uhubctl lists them" if board else "") +
              " (--force overrides this refusal)")
        return 2
    if no:
        print("forced past: " + no)
    if dry:
        print("dry run, not run: uhubctl " + " ".join(cmd[1:]))
        return 0
    try:
        p = run(cmd, capture_output=True, text=True, timeout=seconds + 60)
    except (OSError, subprocess.TimeoutExpired) as e:
        print("uhubctl failed: %s; check the port with uhubctl" % type(e).__name__)
        return 1
    print((p.stdout or "") + (p.stderr or ""), end="")
    return 0 if p.returncode == 0 else 1


# ---- side effects ----
def run(cmd, log, timeout=90, dry=False):
    log.write("$ " + " ".join(cmd) + "\n")
    if dry:
        log.write("(dry run)\n")
        return 0, ""
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        out = (p.stdout or "") + (p.stderr or "")
        rc = p.returncode
    except subprocess.TimeoutExpired:
        out, rc = "timeout", 124
    log.write(out + "\n")
    return rc, out


def scan(serial, tmp, log, dry):
    dat = os.path.join(tmp, serial + ".dat")
    open(dat, "w", encoding="utf-8").write(DAT.format(serial=serial))
    rc, out = run([DBGJTAG, "-f", dat, "-S", "pathlength"], log, dry=dry)
    return classify_scan(out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    ap.add_argument("--serial", required=True)
    ap.add_argument("--dry-run", action="store_true", help="print the commands without running them")
    ap.add_argument("--no-cycle", action="store_true", help="skip rung 4, the hub port power cycle")
    ap.add_argument("--logdir", default=os.path.expanduser("<scratch>/runs/recovery"))
    a = ap.parse_args(argv)
    os.makedirs(a.logdir, exist_ok=True)
    mask = lambda s: s.replace(a.serial, "<probe serial>")
    log = open(os.path.join(a.logdir, "ladder-%s.log" % time.strftime("%H%M%S")), "w")
    tmp = tempfile.mkdtemp(prefix="frl-ladder-")
    scans = []
    say = lambda m: print(mask(m))

    # rung 1
    rc, hubs = run([UHUBCTL], log, dry=a.dry_run)
    port = find_port(hubs, a.serial)
    seen = port is not None
    say("rung 1 enumerate: " + ("probe on hub %s port %s" % port if seen else "probe NOT on any hub port" + (" (dry run)" if a.dry_run else "")))
    if not seen and not a.dry_run:
        return finish(a, False, scans, log)
    # rung 2
    c = scan(a.serial, tmp, log, a.dry_run); scans.append(("jtag-scan", c)); say("rung 2 jtag-scan: " + c)
    # rung 3
    if c != "passed":
        run([XDS110RESET, "-s", a.serial, "-a", "assert"], log, dry=a.dry_run); time.sleep(0 if a.dry_run else 2)
        c = scan(a.serial, tmp, log, a.dry_run)
        run([XDS110RESET, "-s", a.serial, "-a", "deassert"], log, dry=a.dry_run); time.sleep(0 if a.dry_run else 3)
        c2 = scan(a.serial, tmp, log, a.dry_run)
        scans.append(("reset-line", c2 if c != "passed" else c)); say("rung 3 reset-line: held=%s released=%s" % (c, c2))
        if c == "passed" or c2 == "passed":
            scans[-1] = ("reset-line", "passed")
    # rung 4
    cycle = scans[-1][1] != "passed" and not a.no_cycle and port
    if cycle:
        cycle, why = may_power_cycle(port)
        if not cycle:
            say("rung 4 port-cycle: skipped, " + why)
    if cycle:
        hub, p = port
        run([UHUBCTL, "-l", hub, "-p", str(p), "-a", "cycle", "-d", "6"], log, dry=a.dry_run)   # that one port only
        time.sleep(0 if a.dry_run else 8)
        # the cycle can leave the debug port silent until the reset line is held for one connect (G3519 note)
        run([XDS110RESET, "-s", a.serial, "-a", "assert"], log, dry=a.dry_run); time.sleep(0 if a.dry_run else 2)
        c = scan(a.serial, tmp, log, a.dry_run)
        run([XDS110RESET, "-s", a.serial, "-a", "deassert"], log, dry=a.dry_run); time.sleep(0 if a.dry_run else 3)
        c2 = scan(a.serial, tmp, log, a.dry_run)
        scans.append(("port-cycle", "passed" if "passed" in (c, c2) else c2)); say("rung 4 port-cycle: held=%s released=%s" % (c, c2))
    return finish(a, True, scans, log)


def finish(a, seen, scans, log):
    v = verdict(seen, scans) if not a.dry_run else "DRY-RUN"
    worked = next((r for r, c in scans if c == "passed"), None)
    print("verdict: %s%s" % (v, " (worked at rung: %s)" % worked if worked else ""))
    if v in NEXT:
        print("next: " + NEXT[v].replace("<serial>", "<probe serial>"))
    print("log: " + log.name)
    return 0 if v == "UP" else 1


if __name__ == "__main__":
    sys.exit(main())
