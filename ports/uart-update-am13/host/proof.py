#!/usr/bin/env python3
"""One proof run for the UART update on the LP-AM13E230. Needs pyserial and TI's OpenOCD (for the reset through the probe).

  python3 host/proof.py --serial <probe serial> --images out [--log logs/run1.txt]

Steps (each prints PASS or FAIL; the exit code is the number of FAILs):
  1 update the board to image v1, see "APP v1" start as a trial and confirm itself
  2 update to image v2, see "APP v2", then a reset starts it as confirmed
  3 send a v3 image with one flipped bit (its CRC is the original's): refused, and the old image (v2) is the one running
  4 send v3 again with one corrupted frame: the frame CRC catches it, the block is sent again, the update completes; v3 never confirms itself, so
    the next reset rolls back to v2, and the one after that stays on v2
  5 stop an update half way (the port is closed), reconnect, resume from the offset the bootloader reports, finish; the new image confirms
Image header versions count up from what the bootloader reports as running, so every update is newer than what is installed.
"""
import argparse, struct, sys, time, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uu

fails = 0
T0 = time.time()


def say(msg):
    print("%7.2f %s" % (time.time() - T0, msg)); sys.stdout.flush()


def check(name, ok, detail=""):
    global fails
    if not ok:
        fails += 1
    say("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))
    return ok


def enter_update(L, rs):
    """Ask the running application for update mode (U), else reset through the probe and send hellos in the 50 ms window."""
    L.s.reset_input_buffer(); L.buf = b""
    L.s.write(b"U"); time.sleep(0.4)
    h = L.hello(timeout=2.0)
    if h:
        return h
    rs.reset()
    return L.hello(timeout=3.0)


def run_update(L, h, img_a, img_b, version, **kw):
    img = img_a if h["target_slot"] == 0 else img_b
    st = {}
    t0 = time.time()
    ok, why = uu.push(L, img, version, st, **kw)
    return ok, why, st, time.time() - t0, len(img)


def after(L, seconds):
    lines = uu.watch(L, seconds, echo=False)
    for t, l in lines:
        say("    console %5.2f %s" % (t, l))
    return lines


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True)
    ap.add_argument("--images", default="out")
    a = ap.parse_args()
    im = {(v, s): open("%s/app_v%d_%s.bin" % (a.images, v, s), "rb").read() for v in (1, 2, 3) for s in "AB"}
    L = uu.Link(a.serial)
    rs = uu.Resetter(a.serial)
    try:
        h = enter_update(L, rs)
        if not check("0 bootloader answers", h is not None, str(h)):
            return 1
        cur = h["running_version"]
        # 1
        ok, why, st, dt, n = run_update(L, h, im[1, "A"], im[1, "B"], cur + 1)
        check("1 update to v1 accepted", ok, "%d bytes in %.3f s (%.0f bytes/s) stats=%s" % (n, dt, n / dt, st))
        b = uu.banners(after(L, 3.5))
        check("1 v1 starts as a trial and confirms", len(b) >= 1 and b[0].get("app") == "v1" and b[0].get("boot") == "trial", str(b[:1]))
        cur += 1
        # 2
        h = enter_update(L, rs)
        check("2 running version reported", h["running_version"] == cur, "running_version=%d expected %d" % (h["running_version"], cur))
        ok, why, st, dt, n = run_update(L, h, im[2, "A"], im[2, "B"], cur + 1)
        check("2 update to v2 accepted", ok, "%d bytes in %.3f s (%.0f bytes/s) stats=%s" % (n, dt, n / dt, st))
        b = uu.banners(after(L, 3.5))
        check("2 v2 starts as a trial", len(b) >= 1 and b[0].get("app") == "v2" and b[0].get("boot") == "trial", str(b[:1]))
        cur += 1
        rs.reset()
        b = uu.banners(after(L, 1.5))
        check("2 after a reset v2 starts as confirmed", len(b) >= 1 and b[0].get("app") == "v2" and b[0].get("boot") == "confirmed", str(b[:1]))
        if b:
            say("    start-up: bootloader %s us in all, %s us of it checking images, %s us in the update window" % (b[0].get("bl_us"), b[0].get("verify_us"), b[0].get("wait_us")))
        # 3
        h = enter_update(L, rs)
        flip = (len(im[3, "A"]) // 2) * 8 + 3
        ok, why, st, dt, n = run_update(L, h, im[3, "A"], im[3, "B"], cur + 1, flip_image_bit=flip)
        check("3 image with a flipped bit refused", (not ok) and why == ("end", 3), "why=%s" % (why,))
        h2 = L.request("H")
        h2 = uu.parse_hello(h2[1]) if h2 and h2[0] == "h" else None
        check("3 bootloader still reports v2 as the image to keep", h2 is not None and h2["running_version"] == cur, str(h2))
        L.s.write(uu.frame("G")); b = uu.banners(after(L, 1.5))
        check("3 old image (v2) is the one running", len(b) >= 1 and b[0].get("app") == "v2" and b[0].get("boot") == "confirmed", str(b[:1]))
        # 4
        h = enter_update(L, rs)
        ok, why, st, dt, n = run_update(L, h, im[3, "A"], im[3, "B"], cur + 1, corrupt_block=3)
        check("4 corrupted frame caught and sent again", ok and st.get("naks", 0) >= 1, "stats=%s why=%s" % (st, why))
        b = uu.banners(after(L, 4.0))
        check("4 v3 starts as a trial and never confirms", len(b) >= 1 and b[0].get("app") == "v3" and b[0].get("boot") == "trial", str(b[:1]))
        rs.reset(); b = uu.banners(after(L, 1.5))
        check("4 next reset rolls back to v2", len(b) >= 1 and b[0].get("app") == "v2" and b[0].get("boot") == "confirmed", str(b[:1]))
        rs.reset(); b = uu.banners(after(L, 1.5))
        check("4 and the one after stays on v2", len(b) >= 1 and b[0].get("app") == "v2" and b[0].get("boot") == "confirmed", str(b[:1]))
        # 5
        h = enter_update(L, rs)
        half = (len(im[1, "A"]) // 2) // uu.BLOCK * uu.BLOCK
        ok, why, st, dt, n = run_update(L, h, im[1, "A"], im[1, "B"], cur + 1, stop_after=half)
        check("5 update stopped half way", (not ok) and why[0] == "stopped", "why=%s" % (why,))
        L.close(); time.sleep(0.5); L = uu.Link(a.serial)
        h = L.hello(timeout=3.0)
        check("5 bootloader still holds the session", h is not None and h["session"] == 1 and h["s_next"] == half, str(h))
        ok, why, st, dt, n = run_update(L, h, im[1, "A"], im[1, "B"], cur + 1)
        check("5 resumed at the reported offset and finished", ok and st.get("resumed_at") == half, "resumed_at=%s stats=%s" % (st.get("resumed_at"), st))
        b = uu.banners(after(L, 3.5))
        check("5 resumed image starts and confirms", len(b) >= 1 and b[0].get("app") == "v1" and b[0].get("boot") == "trial", str(b[:1]))
    finally:
        rs.close()
    say("RESULT %s (%d fails)" % ("PASS" if fails == 0 else "FAIL", fails))
    return fails


if __name__ == "__main__":
    sys.exit(main())
