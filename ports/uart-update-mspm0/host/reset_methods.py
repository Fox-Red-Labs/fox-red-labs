#!/usr/bin/env python3
"""Which resets restart a running G5187 without halting it? For each method: let the application run, reset, and report whether a new banner (a restart) appears and
how long after the reset call. Needs the application from out/ running.
  python3 host/reset_methods.py --serial <probe serial> [--tries 3]
Methods: sysresetreq (OpenOCD, a write to AIRCR, core not halted) and xds110 (TI's xds110reset, which pulses the reset line).
"""
import argparse, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mspm0_host as M
uu = M.uu

ap = argparse.ArgumentParser(); ap.add_argument("--serial", required=True); ap.add_argument("--tries", type=int, default=3); a = ap.parse_args()
L = uu.Link(a.serial)
for mode in ("sysresetreq", "xds110"):
    os.environ["RESET"] = mode
    rs = M.Resetter(a.serial)
    try:
        for i in range(a.tries):
            uu.watch(L, 0.5, echo=False)
            t0 = time.time(); out = rs.reset()
            lines = uu.watch(L, 1.5, echo=False)
            b = uu.banners(lines)
            print("%-12s try %d: %s (banner %.3f s after the call) %s" % (mode, i + 1, "RESTARTED" if b else "no restart seen in 1.5 s", b[0]["t"] if b else -1, (b[0]["line"] if b else "")))
    finally:
        rs.close()
