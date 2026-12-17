#!/usr/bin/env python3
"""Reset the chip with the reset line at random moments of a long update (the 54 kB images in out/big, about 2.3 s) and look at what the chip does afterwards.
  python3 host/reset_in_write.py --serial <probe serial> [--rounds 20] [--seed 1] [--images out/big]
Each round: update to the next version, reset at a random time 0 to 2.4 s after the start frame (after the update ends if the time is later), wait 1.5 s for a banner.
Without a banner the chip is attached to with OpenOCD (without a reset), halted, and its program counter, stack pointer, registers, fault status and the first
words of both slot headers are printed; then a reset through the reset line must bring a banner back. Prints one line per round.
"""
import argparse, os, random, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mspm0_host as M
uu = M.uu
ap = argparse.ArgumentParser(); ap.add_argument("--serial", required=True); ap.add_argument("--rounds", type=int, default=20); ap.add_argument("--seed", type=int, default=1)
ap.add_argument("--images", default="out/big"); ap.add_argument("--window", type=float, default=2.4)
a = ap.parse_args()
rnd = random.Random(a.seed)
im = {(v, s): open("%s/app_v%d_%s.bin" % (a.images, v, s), "rb").read() for v in (1, 2) for s in "AB"}
L = uu.Link(a.serial); os.environ["RESET"] = "xds110"; rs = M.Resetter(a.serial)
def enter():
    L.s.reset_input_buffer(); L.buf = b""; L.s.write(b"U"); time.sleep(0.4)
    h = L.hello(timeout=2.0)
    if h: return h
    rs.reset(); time.sleep(1.0); L.s.reset_input_buffer(); L.s.write(b"U"); time.sleep(0.4)
    return L.hello(timeout=3.0)
def inspect():
    os.environ["RESET"] = "sysresetreq"
    o = M.Resetter(a.serial)      # attaches with OpenOCD, no reset
    try:
        o.cmd("halt")
        print("   state:", o.cmd("reg pc").strip(), o.cmd("reg sp").strip(), o.cmd("reg lr").strip(), o.cmd("reg r0").strip(), o.cmd("reg xpsr").strip())
        print("   vector words 0x0..0xC:", o.cmd("mdw 0x0 4").strip())
        print("   slot A header:", o.cmd("mdw 0x2400 8").strip()); print("   slot B header:", o.cmd("mdw 0x11000 8").strip())
    finally:
        o.close(); os.environ["RESET"] = "xds110"
bad = 0; counts = {}
for i in range(a.rounds):
    h = enter()
    if not h:
        print("round %d: no bootloader to start from" % (i + 1)); bad += 1; break
    old = h["running_version"]; v = 1 + i % 2; delay = rnd.uniform(0, a.window)
    img = im[v, "A"] if h["target_slot"] == 0 else im[v, "B"]
    st = {}; mark = {"t": None, "ph": "before start"}
    def on_ack(n):
        if n == -1:
            mark["t"] = time.time(); mark["ph"] = "start frame"
            threading.Timer(delay, fire).start()
        elif n == -2: mark["ph"] = "end frame"
        else: mark["ph"] = "data %d of %d" % (n, len(img))
    def fire():
        mark["at"] = mark["ph"]; mark["when"] = time.time() - mark["t"]; st["abort"] = True; rs.reset()
    ok, why = uu.push(L, img, old + 1, st, on_ack=on_ack)
    time.sleep(0.2)
    b = uu.banners(uu.watch(L, 1.5, echo=False))
    print("round %2d reset planned %.3f s: %s; push %s; %s" % (i + 1, delay, ("fired %.3f s in, during %s" % (mark["when"], mark["at"])) if "at" in mark else "after the update ended",
          ok or why, ("banner: " + b[0]["line"][:60]) if b else "NO BANNER"), flush=True)
    if not b:
        bad += 1; inspect(); rs.reset(); time.sleep(0.3)
        b2 = uu.banners(uu.watch(L, 1.5, echo=False)); print("   after a second reset through the reset line:", ("banner " + b2[0]["line"][:60]) if b2 else "STILL NO BANNER", flush=True)
print("RESULT %d rounds without a banner after the first reset, of %d" % (bad, i + 1)); rs.close()
