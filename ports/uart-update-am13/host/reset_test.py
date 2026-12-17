#!/usr/bin/env python3
"""Reset the chip through the probe at random points while an update is being written, and check that a bootable image is there afterwards.

  python3 host/reset_test.py --serial <probe serial> --images out [--uniform 12] [--start 3] [--end 6] [--seed 1]

Each iteration: ask the application for update mode (U), send an image (alternating v1 and v2, each one version newer than what runs), and at a chosen moment
write SYSRESETREQ through the probe (TI's OpenOCD over SWD, the core is not halted). Moments: uniform = a random time in 0 to 0.75 s after the start frame
(the whole update takes about 0.55 s, so some resets land after it); start = 0 to 40 ms after the start frame (the header sector erase); end = 0 to 30 ms after the end frame is sent
(the image check and the header write). After the reset the console is read for 4.5 s: PASS means an APP banner of the old or the new image, boot=confirmed
for the old one, trial and then a CONFIRM line for the new one (or, when the reset fell after the end frame, the new image's trial banner and a valid image after the next plain reset), and ALIVE lines after it. If a reset hits when the update has finished the new image runs.
"""
import argparse, os, random, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uu

T0 = time.time()


def say(m):
    print("%7.2f %s" % (time.time() - T0, m)); sys.stdout.flush()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True); ap.add_argument("--images", default="out")
    ap.add_argument("--uniform", type=int, default=12); ap.add_argument("--start", type=int, default=3); ap.add_argument("--end", type=int, default=6)
    ap.add_argument("--seed", type=int, default=1)
    a = ap.parse_args()
    rnd = random.Random(a.seed)
    im = {(v, s): open("%s/app_v%d_%s.bin" % (a.images, v, s), "rb").read() for v in (1, 2) for s in "AB"}
    plan = [("uniform", rnd.uniform(0.0, 0.75)) for _ in range(a.uniform)] + [("start", rnd.uniform(0.0, 0.04)) for _ in range(a.start)] + \
           [("end", rnd.uniform(0.0, 0.03)) for _ in range(a.end)]
    rnd.shuffle(plan)
    L = uu.Link(a.serial); rs = uu.Resetter(a.serial)
    fails = 0; rows = []
    try:
        L.s.write(b"U"); time.sleep(0.4)
        h = L.hello(timeout=3.0)
        if not h:
            say("FAIL no bootloader at start"); return 1
        for i, (mode, delay) in enumerate(plan, 1):
            if not h:
                L.s.reset_input_buffer(); L.s.write(b"U"); time.sleep(0.4); h = L.hello(timeout=2.0)
                if not h:
                    rs.reset(); h = L.hello(timeout=3.0)
            if not h:
                say("FAIL iteration %d: no bootloader to start from" % i); fails += 1; break
            old = h["running_version"]; new = old + 1
            v = 1 + (i % 2)
            img = im[v, "A"] if h["target_slot"] == 0 else im[v, "B"]
            tm = []; st = {}; pos = {"acked": 0, "phase": "before start", "t_start": None, "t_reset": None}

            def fire():
                pos["t_reset"] = time.time(); pos["at"] = pos["phase"]; st["abort"] = True; rs.reset()

            def on_ack(n):
                if n == -1:
                    pos["t_start"] = time.time(); pos["phase"] = "start frame (header sector erase)"
                    if mode in ("uniform", "start"):
                        tm.append(threading.Timer(delay, fire)); tm[-1].start()
                elif n == -2:
                    pos["phase"] = "end frame (image check, header write)"
                    if mode == "end":
                        tm.append(threading.Timer(delay, fire)); tm[-1].start()
                else:
                    pos["acked"] = n; pos["phase"] = "data, %d of %d bytes acknowledged" % (n, len(img))

            ok, why = uu.push(L, img, new, st, on_ack=on_ack)
            for t_ in tm:
                t_.cancel()
            time.sleep(0.2)
            lines = uu.watch(L, 4.5, echo=False)
            b = uu.banners(lines)
            alive = [l for t, l in lines if l.startswith("ALIVE")]
            conf = [l for t, l in lines if l.startswith("CONFIRM")]
            reset_at = (pos["t_reset"] - pos["t_start"]) if pos.get("t_reset") and pos.get("t_start") else None
            res = "PASS"; what = ""
            if not b:
                res = "FAIL"; what = "no APP banner in 4.5 s"
            else:
                bb = b[0]; hd = int(bb.get("hdr", -1))
                if hd == old and bb.get("boot") == "confirmed":
                    what = "old image v%s hdr %d kept" % (bb.get("app")[1:], hd)
                elif hd == new and bb.get("boot") == "trial" and conf and "status=0" in conf[0]:
                    what = "new image v%s hdr %d running and confirmed" % (bb.get("app")[1:], hd)
                elif hd == new and bb.get("boot") == "trial" and pos.get("t_reset") and pos.get("at", "").startswith("end frame"):
                    # the reset fell after the end frame: the image was already complete and started as a trial; the reset cut its confirm window short.
                    # Passes if the next plain reset boots a valid image.
                    rs.reset(); b2 = uu.banners(uu.watch(L, 1.5, echo=False))
                    if b2:
                        what = "new image hdr %d complete, trial banner seen, reset cut the confirm; next plain reset boots %s hdr %s (%s)" % (hd, b2[0].get("app"), b2[0].get("hdr"), b2[0].get("boot"))
                    else:
                        res = "FAIL"; what = "next plain reset gave no banner"
                else:
                    res = "FAIL"; what = "unexpected banner %s" % bb["line"]
                if not alive:
                    res = "FAIL"; what += "; no ALIVE lines"
            if res == "FAIL":
                fails += 1
            say("%s #%d %-7s reset %s after start frame; at: %s; push: %s; %s" % (res, i, mode, "%.3f s" % reset_at if reset_at is not None else "never fired", pos.get("at", "-"), ok if ok else why, what))
            rows.append((i, mode, reset_at, pos.get("at"), res, what))
            h = None
        for k in range(2):
            rs.reset(); b = uu.banners(uu.watch(L, 1.5, echo=False))
            r = "PASS" if b and b[0].get("boot") == "confirmed" else "FAIL"
            if r == "FAIL":
                fails += 1
            say("%s final reset %d: %s" % (r, k + 1, b[0]["line"] if b else "no banner"))
    finally:
        rs.close()
    say("RESULT %s: %d iterations, %d fails" % ("PASS" if fails == 0 else "FAIL", len(rows), fails))
    return fails


if __name__ == "__main__":
    sys.exit(main())
