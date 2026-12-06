#!/usr/bin/env python3
"""Fit Embassy's Instant::now() and the 500 ms toggle count against the Mac clock over many samples.

  python3 host/tick_fit.py --port /dev/cu.usbmodem<probe serial>1 [--secs 660] [--every 2.0] [--csv logs/tick-fit.csv]

Needs pyserial. Every `every` seconds it sends `ticks` then `count` and records, for each reply, the Mac's
monotonic time just before the write (t_send) and just after the line came back (t_recv). The slope of a
least-squares line through (t_mid, device value) gives the rate; a constant USB latency changes only the
intercept. The slope is also fitted on t_send and on t_recv alone: if the three agree, latency does not bias it.
It also prints what the old two-point window (first and last sample only) would have read.
"""
import argparse, time, statistics
import serial

p = argparse.ArgumentParser()
p.add_argument("--port", required=True, help="/dev/cu.usbmodem<probe serial>1")
p.add_argument("--secs", type=float, default=660)
p.add_argument("--every", type=float, default=2.0)
p.add_argument("--csv", default="")
a = p.parse_args()

s = serial.Serial(a.port, 115200, timeout=1.0)
time.sleep(0.2); s.write(b"\n"); time.sleep(0.1); s.reset_input_buffer()


def ask(c):
    t0 = time.monotonic(); s.write(c.encode() + b"\n"); r = s.readline(); t1 = time.monotonic()
    r = r.decode(errors="replace").strip()
    return (int(r) if r.isdigit() else None), t0, t1


def fit(xs, ys):
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs); sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    b = sxy / sxx; a0 = my - b * mx
    res = [y - (a0 + b * x) for x, y in zip(xs, ys)]
    se = (sum(r * r for r in res) / (n - 2) / sxx) ** 0.5
    return b, se, max(abs(r) for r in res)


rows = []
start = time.monotonic()
k = 0
while time.monotonic() - start < a.secs:
    nxt = start + k * a.every; k += 1
    d = nxt - time.monotonic()
    if d > 0: time.sleep(d)
    u, ut0, ut1 = ask("ticks"); c, ct0, ct1 = ask("count")
    if u is not None and c is not None:
        rows.append((ut0, ut1, u, ct0, ct1, c))
if a.csv:
    with open(a.csv, "w") as f:
        f.write("ticks_send,ticks_recv,ticks_us,count_send,count_recv,count\n")
        for r in rows: f.write(",".join(f"{v:.6f}" if isinstance(v, float) else str(v) for v in r) + "\n")

n = len(rows); span = rows[-1][1] - rows[0][0]
print(f"{n} samples over {span:.1f} s on the Mac clock")
lat = sorted((r[1] - r[0]) * 1000 for r in rows)
print(f"ticks round trip ms: min {lat[0]:.2f} median {lat[n//2]:.2f} p95 {lat[int(n*.95)]:.2f} max {lat[-1]:.2f}")
us = [r[2] / 1e6 for r in rows]
for name, xs in (("t_send", [r[0] for r in rows]), ("t_mid", [(r[0] + r[1]) / 2 for r in rows]), ("t_recv", [r[1] for r in rows])):
    b, se, mx = fit(xs, us)
    print(f"ticks vs {name}: slope {b:.6f} = {(b-1)*100:+.4f} percent ({(b-1)*1e6:+.0f} ppm), std error {se*1e6:.1f} ppm, largest residual {mx*1000:.2f} ms")
two = ((rows[-1][2] - rows[0][2]) / 1e6) / (((rows[-1][0] + rows[-1][1]) - (rows[0][0] + rows[0][1])) / 2) - 1
print(f"two-point window on the first and last sample: {two*100:+.4f} percent")
# 60 s two-point windows over the run: spread caused by latency jitter
w = []
for i in range(n):
    for j in range(i + 1, n):
        if (rows[j][0] - rows[i][0]) >= 60:
            w.append(((rows[j][2] - rows[i][2]) / 1e6 / (((rows[j][0] + rows[j][1]) - (rows[i][0] + rows[i][1])) / 2) - 1) * 100); break
if w: print(f"60 s two-point windows: {len(w)} windows, min {min(w):+.3f} median {statistics.median(w):+.3f} max {max(w):+.3f} percent")
cs = [r[5] for r in rows]; cm = [(r[3] + r[4]) / 2 for r in rows]
b, se, mx = fit(cm, cs)
print(f"toggles vs t_mid: {b:.5f} toggles per second on the Mac clock ({1000/b:.2f} ms each); 2.0 expected; {(b/2-1)*100:+.4f} percent")
# the old check: count over the first 30 s
j = next(i for i in range(n) if cm[i] - cm[0] >= 30)
print(f"toggle count in the first {cm[j]-cm[0]:.2f} s: {cs[j]-cs[0]} (the old check passed when within 1.5 of {(cm[j]-cm[0])/0.5:.1f})")
print(f"toggle count in the whole run: {cs[-1]-cs[0]} in {cm[-1]-cm[0]:.1f} s; {(cm[-1]-cm[0])/0.5:.1f} expected on the Mac clock")
tk = (rows[-1][2] - rows[0][2]) / 1e6
print(f"toggles against Embassy time: {cs[-1]-cs[0]} in {tk:.2f} s of Embassy time ({(cs[-1]-cs[0])/(tk/0.5):.5f} of expected)")
