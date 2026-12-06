#!/usr/bin/env python3
"""Compare the board's 1 ms tick count with the Mac's clock over a window, with a straight-line fit.
python3 host/clock_check.py --port /dev/cu.usbmodem<serial>1 [--seconds 330] [--every 3] [--log logs/clock]
Asks the console for TICKS every few seconds; each answer is paired with the Mac's monotonic clock at the middle of the exchange.
The slope of board milliseconds against Mac milliseconds is 1 + the clock error. Nothing else runs on the board in the window."""
import argparse, json, re, time, serial
ap = argparse.ArgumentParser(); ap.add_argument("--port", required=True); ap.add_argument("--seconds", type=float, default=330); ap.add_argument("--every", type=float, default=3); ap.add_argument("--log")
a = ap.parse_args()
s = serial.Serial(a.port, 921600, timeout=0.05); s.reset_input_buffer()
def ticks():
    s.reset_input_buffer(); t0 = time.perf_counter(); s.write(b"TICKS\n"); buf = b""
    while b"#DONE TICKS\n" not in buf:
        buf += s.read(max(1, s.in_waiting))
        if time.perf_counter() - t0 > 2: return None
    t1 = time.perf_counter()
    m = re.search(rb"#TICKS ms=(\d+) cyc=(\d+)", buf)
    return (t0 + t1) / 2, int(m.group(1)), (t1 - t0)
pts = []; start = time.perf_counter()
while time.perf_counter() - start < a.seconds:
    r = ticks()
    if r: pts.append(r)
    time.sleep(a.every)
n = len(pts); T = [p[0] - pts[0][0] for p in pts]; B = [(p[1] - pts[0][1]) / 1000 for p in pts]
mt = sum(T) / n; mb = sum(B) / n
slope = sum((t - mt) * (b - mb) for t, b in zip(T, B)) / sum((t - mt) ** 2 for t in T)
res = [b - (mb + slope * (t - mt)) for t, b in zip(T, B)]
rms = (sum(r * r for r in res) / n) ** 0.5
out = dict(points=n, window_s=T[-1], slope=slope, error_percent=(slope - 1) * 100, error_ppm=(slope - 1) * 1e6, residual_rms_ms=rms * 1000,
           board_ms_total=pts[-1][1] - pts[0][1], host_s_total=T[-1], max_exchange_ms=max(p[2] for p in pts) * 1000)
print(json.dumps(out, indent=1))
if a.log: json.dump(out, open(a.log + ".json", "w"), indent=1)
