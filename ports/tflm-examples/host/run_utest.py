#!/usr/bin/env python3
"""run_utest.py --port <console> --kind tflm|unity [--runs 3] [--log out.txt]
Sends 'g' to an image built as utest-* (an example's own test program, unedited) or cmsisnn-* (Arm's CMSIS-NN unit tests under Unity);
the board runs the whole program once per 'g' and ends with `UTEST-EXIT <code>`. Prints each run's verdict:
  tflm : the test's own `~~~ALL TESTS PASSED~~~` (hello_world) or `[  PASSED  ] n tests.` with no `[  FAILED  ]` (micro_speech)
  unity: Unity's summary `N Tests M Failures K Ignored` and `OK`; the per-test `CYC <name> <cycles>` lines are kept in the log
Exit status 0 when every run passed."""
import argparse, re, sys, time

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True); ap.add_argument("--kind", required=True, choices=["tflm", "unity"])
ap.add_argument("--runs", type=int, default=3); ap.add_argument("--log"); ap.add_argument("--timeout", type=float, default=120)
a = ap.parse_args()
import serial
s = serial.Serial(a.port, 2000000, timeout=1)
log = open(a.log, "w") if a.log else None
bad = 0
for run in range(1, a.runs + 1):
    s.reset_input_buffer(); s.write(b"g"); buf = b""; t0 = time.time()
    while not re.search(rb"UTEST-EXIT -?\d+", buf) and time.time() - t0 < a.timeout:
        buf += s.read(4096)
    txt = buf.decode("latin1"); dt = time.time() - t0
    if log: log.write("=== run %d (%.1f s)\n%s\n" % (run, dt, txt))
    if a.kind == "tflm":
        ok = "UTEST-EXIT 0" in txt and "[  FAILED  ]" not in txt and ("~~~ALL TESTS PASSED~~~" in txt or re.search(r"\[  PASSED  \] \d+ tests", txt) is not None)
        n = re.search(r"\[  PASSED  \] (\d+) tests", txt)
        print("run %d: %s (%s)  %.1f s" % (run, "PASS" if ok else "FAIL", ("%s tests" % n.group(1)) if n else "ALL TESTS PASSED line", dt))
    else:
        m = re.search(r"(\d+) Tests (\d+) Failures (\d+) Ignored", txt)
        ok = bool(m) and m.group(2) == "0" and "OK" in txt
        print("run %d: %s (%s)  %.1f s" % (run, "PASS" if ok else "FAIL", "%s tests, %s failures, %s ignored" % m.groups() if m else "no Unity summary", dt))
    bad += not ok
sys.exit(1 if bad else 0)
