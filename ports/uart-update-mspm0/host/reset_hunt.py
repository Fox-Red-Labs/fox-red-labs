#!/usr/bin/env python3
"""Does a reset method ever leave the board without a banner? Each round: update the application (alternating v1 and v2, so a trial boot and a confirm write happen),
let it run 3.5 s, reset one way, and wait 1.5 s for the banner. On the first silent round it halts the core and prints its registers.
  RESET=sysresetreq|xds110 python3 host/reset_hunt.py --serial <probe serial> [--rounds 30] [--mode app]     (--mode app: reset by sending R to the application, the software reset)
"""
import argparse, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mspm0_host as M
uu = M.uu
ap = argparse.ArgumentParser(); ap.add_argument("--serial", required=True); ap.add_argument("--rounds", type=int, default=30); ap.add_argument("--mode", default=""); ap.add_argument("--images", default="out")
a = ap.parse_args()
im = {(v, s): open("%s/app_v%d_%s.bin" % (a.images, v, s), "rb").read() for v in (1, 2) for s in "AB"}
L = uu.Link(a.serial); rs = M.Resetter(a.serial) if a.mode != "app" else None
def enter():
    L.s.reset_input_buffer(); L.buf = b""; L.s.write(b"U"); time.sleep(0.4)
    h = L.hello(timeout=2.0)
    if h or rs is None: return h
    rs.reset(); time.sleep(1.0); L.s.reset_input_buffer(); L.s.write(b"U"); time.sleep(0.4)   # the reset call can outlast the 50 ms window: ask the application again
    return L.hello(timeout=3.0)
silent = 0
print("method:", a.mode or os.environ.get("RESET", "xds110"))
for i in range(a.rounds):
    h = enter(); v = 1 + i % 2
    ok, why = uu.push(L, im[v, "A"] if h["target_slot"] == 0 else im[v, "B"], h["running_version"] + 1, {})
    uu.watch(L, 3.5, echo=False)
    if rs is None: L.s.write(b"R")
    else: rs.reset()
    b = uu.banners(uu.watch(L, 1.5, echo=False))
    print("round %2d update %s %s then reset: %s" % (i + 1, ok, why, "banner seen" if b else "NO BANNER"), flush=True)
    if not b:
        silent += 1
        if rs is not None and os.environ.get("RESET", "xds110") != "xds110":
            print(rs.cmd("halt"), "pc/sp/lr/r0:", rs.cmd("reg pc"), rs.cmd("reg sp"), rs.cmd("reg lr"), rs.cmd("reg r0"), flush=True)
        break
print("RESULT %d silent of %d rounds run" % (silent, i + 1))
if rs: rs.close()
