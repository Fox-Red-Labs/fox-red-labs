#!/usr/bin/env python3
"""Listens for the IDLE lines (one per 10 s of kernel time) after a suite run and fits kernel time against the Mac clock over at least 5 minutes.
  python3 host/clock.py --port /dev/cu.usbmodem<probe serial>1 [--seconds 330]
Prints the slope (kernel seconds per Mac second) and the difference in parts per million. The Mac stamps each line when it arrives; lines
are 17 octets at 115,200 baud (1.5 ms), so the stamp error is a few ms and, over 300 s, resolves about 20 ppm."""
import argparse, time, sys
import serial
ap = argparse.ArgumentParser(); ap.add_argument("--port", required=True); ap.add_argument("--seconds", type=float, default=330.0); ap.add_argument("--tick", type=float, default=10000.0)
a = ap.parse_args()
s = serial.Serial(a.port, 115200, timeout=0.2)
pts = []; buf = b""; t0 = time.time()
while time.time() - t0 < a.seconds:
    buf += s.read(256)
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1); now = time.time()
        line = line.decode("ascii", "replace").strip()
        if line.startswith("IDLE ticks="):
            pts.append((now, int(line.split("=")[1]) / a.tick)); print("%.3f %s" % (now - t0, line)); sys.stdout.flush()
n = len(pts)
if n < 5: print("CLOCK too few points: %d" % n); sys.exit(3)
mx = sum(p[0] for p in pts) / n; my = sum(p[1] for p in pts) / n
sxx = sum((p[0] - mx) ** 2 for p in pts); sxy = sum((p[0] - mx) * (p[1] - my) for p in pts)
k = sxy / sxx
print("CLOCK points=%d span_mac_s=%.1f slope=%.8f kernel_s_per_mac_s ppm=%.1f (positive: kernel clock fast)" % (n, pts[-1][0] - pts[0][0], k, (k - 1) * 1e6))
