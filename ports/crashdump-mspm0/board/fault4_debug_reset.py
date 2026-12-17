#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Fault 4 on a part where the chip does not reset by itself afterwards: send '4', wait, then do ONE non-erasing debugger reset
(OpenOCD 'reset halt', 'reset run') and decode the record the RAM kept. Needs PROBE_SERIAL and --openocd.
  python3 fault4_debug_reset.py --elf <image>.out --openocd <path> --logs <folder> --tag default [--runs 3]"""
import argparse, os, subprocess, sys, time, re
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "host"))
import crashdump_decode as cd  # noqa: E402
from run_faults import Console  # noqa: E402
ap = argparse.ArgumentParser(); ap.add_argument("--elf", required=True); ap.add_argument("--openocd", required=True)
ap.add_argument("--logs", required=True); ap.add_argument("--tag", default="default"); ap.add_argument("--runs", type=int, default=3)
a = ap.parse_args(); s = os.environ["PROBE_SERIAL"]
con = Console("/dev/cu.usbmodem%s1" % s)
for run in range(1, a.runs + 1):
    con.buf = b""
    if not con.wait_for(rb"READY", 6):
        con.send("?")
    con.wait_for(rb"READY|STATE", 10); con.pump(1.2); con.buf = b""
    con.send("4"); con.pump(6)
    quiet = b"CD1:" not in con.buf
    pre = con.buf.decode("latin1")
    con.buf = b""
    if not quiet:   # the chip reset by itself and printed the record: no debugger reset needed, decode what it printed
        con.wait_for(rb"READY", 6); pre = con.buf.decode("latin1") if False else pre + con.buf.decode("latin1"); text = pre
        try:
            d = cd.decode(text, a.elf); r = d["record"]
            msg = "run %d fault 4: the chip reset by itself; record crc_ok=%s kind=%s flags=%s pc=%s lr=%s cycles=%s" % (
                run, r["crc_ok"], r["kind"], ",".join(d["flags"]), (d["pc"] or {}).get("function"), (d["lr"] or {}).get("function"), (re.search(r"CYC (\d+)", text) or [0, "?"])[1])
        except cd.DecodeError as e:
            msg = "run %d fault 4: output but no decodable record (%s)" % (run, e)
        print(msg); open(os.path.join(a.logs, "fault4-%s-run%d.txt" % (a.tag, run)), "w").write(msg + "\n" + text + "\n"); continue
    subprocess.run([a.openocd, "-f", "interface/xds110.cfg", "-c", "adapter serial " + s, "-c", "adapter speed 2500", "-f", "target/ti_mspm0.cfg",
                    "-c", "init", "-c", "reset halt", "-c", "reset run", "-c", "shutdown"], capture_output=True)
    con.wait_for(rb"READY", 10)
    text = con.buf.decode("latin1")
    msg = "run %d fault 4: no output for 6 s after the command: %s; " % (run, quiet)
    try:
        d = cd.decode(text, a.elf); r = d["record"]
        msg += "after one debugger reset the RAM held a valid record: crc_ok=%s kind=%s flags=%s frame_ok_pc=%s cycles=%s" % (
            r["crc_ok"], r["kind"], ",".join(d["flags"]), (d["pc"] or {}).get("function"), (re.search(r"CYC (\d+)", text) or [0, "?"])[1])
    except cd.DecodeError as e:
        msg += "no record after the debugger reset (%s)" % e
    print(msg)
    open(os.path.join(a.logs, "fault4-%s-run%d.txt" % (a.tag, run)), "w").write(msg + "\n" + pre + "\n--- after the debugger reset ---\n" + text + "\n")
