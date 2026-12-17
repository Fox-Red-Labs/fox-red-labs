#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Fault the crashdump example over the UART on the LP-MSPM0L1306 or LP-MSPM0C1104, decode every record against the ELF, save raw logs.
The image is already flashed (frl flash). Faults are sent only by this script, at least 1 s after READY; the firmware never faults by itself.

  PROBE_SERIAL=<probe serial> python3 tools/frl/lock.py exec --serial <probe serial> -- \
      python3 ports/crashdump-mspm0/board/run_small.py --board mspm0l1306 --elf <image>.out --logs ports/crashdump-mspm0/logs/mspm0l1306 --tag small

Faults 1 to 4 as in host/run_faults.py (function and line must match the FAULT_LINE_n marks in the board's main.c); fault 5 is the soft fault.
A silent board is logged and the script stops: it does not try a recovery by itself. Output: <logs>/faults<tag>-run<N>.txt and a summary line."""
import argparse
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "host"))
import crashdump_decode as cd  # noqa: E402
from run_faults import Console  # noqa: E402

EXPECT = {"1": "fault_null_call", "2": "fault_unaligned", "3": "fault_undefined", "4": "fault_recurse"}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--board", required=True)
    ap.add_argument("--elf", required=True)
    ap.add_argument("--logs", required=True)
    ap.add_argument("--tag", default="")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--faults", default="123456")
    a = ap.parse_args()
    serial = os.environ.get("PROBE_SERIAL")
    if not serial:
        sys.exit("set PROBE_SERIAL to the probe's serial number")
    port = "/dev/cu.usbmodem%s1" % serial
    marks = {}
    for i, l in enumerate(open(os.path.join(HERE, "mspm0l1306", "main.c")).read().splitlines(), 1):
        m = re.search(r"FAULT_LINE_(\d)", l)
        if m:
            marks[m.group(1)] = i
    con = Console(port)
    os.makedirs(a.logs, exist_ok=True)
    hits = total = 0
    for run in range(1, a.runs + 1):
        log = open(os.path.join(a.logs, "faults%s-run%d.txt" % (("-" + a.tag) if a.tag else "", run)), "w")
        for f in a.faults:
            total += 1
            con.buf = b""
            if not con.wait_for(rb"READY", 6):
                con.send("?")
            if not con.wait_for(rb"READY|STATE", 10):
                msg = "run %d fault %s: board silent before the fault; stopping" % (run, f)
                log.write(msg + "\n"); print(msg); log.close()
                print("hits %d of %d (stopped)" % (hits, total)); return 1
            con.pump(1.2)                        # at least 1 s after READY before any fault
            con.buf = b""
            con.send(f)
            got = con.wait_for(rb"CD1:[0-9a-f]+\r?\n", 60 if f == "4" else 8)   # the overflow takes seconds when RAM starts at 0x20000000: the stack runs down through the code region first
            ok, why = False, ""
            if not got:
                msg = "run %d fault %s MISS: no record in 8 s (lockup?); stopping, no recovery tried" % (run, f)
                log.write(msg + "\n" + con.buf.decode("latin1") + "\n"); print(msg); log.close()
                print("hits %d of %d (stopped)" % (hits, total)); return 1
            con.wait_for(rb"REC \d+", 4)
            con.wait_for(rb"READY", 6)
            text = con.buf.decode("latin1")
            cyc = re.search(r"CYC (\d+)", text); stk = re.search(r"STK (\d+)", text); rc = re.search(r"BOOT rc=(0x[0-9a-f]+)", text)
            try:
                d = cd.decode(text, a.elf)
                names = [(d[k] or {}).get("function") for k in ("pc", "lr")]
                lines = [(d[k] or {}).get("line") or "" for k in ("pc", "lr")]
                kind = d["record"]["kind"]
                if f in "56":
                    ok = d["record"]["crc_ok"] and kind == (3 if f == "5" else 2)
                    name_ok = line_ok = None
                else:
                    name_ok = EXPECT[f] in names
                    line_ok = any(l.endswith("main.c:%d" % marks[f]) for l in lines)
                    ok = d["record"]["crc_ok"] and kind in (1, 2) and name_ok and line_ok
                why = "kind=%s crc_ok=%s pc=%s lr=%s flags=%s rc=%s cycles=%s crash_stack_used=%s" % (
                    kind, d["record"]["crc_ok"], names[0], names[1], ",".join(d["flags"]), rc.group(1) if rc else "?",
                    cyc.group(1) if cyc else "?", stk.group(1) if stk else "?")
                if f not in "56" and not name_ok:
                    why += " (function not named)"
                elif f not in "56" and not line_ok:
                    why += " (line differs: %s, wanted main.c:%d)" % (lines, marks[f])
            except cd.DecodeError as e:
                why = "decode error: %s" % e
            hits += ok
            msg = "run %d fault %s %s: %s" % (run, f, "HIT" if ok else "MISS", why)
            print(msg)
            log.write(msg + "\n" + con.buf.decode("latin1") + "\n--\n")
        log.close()
    print("hits %d of %d" % (hits, total))
    return 0


if __name__ == "__main__":
    sys.exit(main())
