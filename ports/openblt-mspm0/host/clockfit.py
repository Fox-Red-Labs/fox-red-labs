#!/usr/bin/env python3
"""Clock check: the demo application prints one line per 80,000,000 CPU cycles (its "t=" counter). A least-squares line through (Mac arrival time, t) over several minutes gives
the board's seconds per Mac second. Usage: clockfit.py --serial <probe serial> --seconds 330"""
import argparse, re, time
import serial
ap = argparse.ArgumentParser(); ap.add_argument("--serial", required=True); ap.add_argument("--seconds", type=int, default=330); ap.add_argument("--baud", type=int, default=115200)
a = ap.parse_args()
s = serial.Serial("/dev/cu.usbmodem%s1" % a.serial, a.baud, timeout=0.05)
pts = []; buf = b""; t0 = time.time()
while time.time() - t0 < a.seconds:
    d = s.read(256)
    if d:
        now = time.time(); buf += d
        while b"\n" in buf:
            ln, buf = buf.split(b"\n", 1)
            m = re.match(r"OBLT-APP v\d+ t=(\d+)", ln.decode(errors="replace"))
            if m: pts.append((now, int(m.group(1))))
n = len(pts); xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
mx = sum(xs) / n; my = sum(ys) / n
slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
res = [y - (my + slope * (x - mx)) for x, y in zip(xs, ys)]
print("lines %d over %.1f s; board seconds per Mac second %.6f (%+.3f percent); residual max %.3f s" % (n, xs[-1] - xs[0], slope, (slope - 1) * 100, max(abs(r) for r in res)))
