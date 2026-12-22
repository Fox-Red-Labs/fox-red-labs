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
               Skipped with --no-cycle. Read docs/research/g3519-lockup-2026-12-20.md first: a cycle can leave the debug port
               silent until the reset line is held for one connect, which rung 3 does.
Nothing is written to the target. Verdicts: UP (a scan passes), NO-TARGET-POWER (scan stuck-at-zero after every rung),
NO-PROBE (probe not on the bus), PROBE-OK-TARGET-SILENT (other).
"""
import argparse, os, re, subprocess, sys, tempfile, time

CCS = "/Applications/ti/ccs2101/ccs/ccs_base/common/uscif"
DBGJTAG = CCS + "/dbgjtag"
XDS110RESET = "/Applications/ti/uniflash_9.6.0/simplelink/imagecreator/bin/xds110reset"
UHUBCTL = "/opt/homebrew/bin/uhubctl"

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
    if scans[-1][1] != "passed" and not a.no_cycle and port:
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
