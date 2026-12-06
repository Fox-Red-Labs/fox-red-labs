#!/usr/bin/env python3
"""Fits the board's clocks against the Mac over many minutes. Needs pyserial.
   python3 -I tick_fit.py --port /dev/cu.usbmodem<probe serial>1 --plan off:900,ext:720 --log ../logs/tick-run1.txt
Reads the 500 ms lines of the tickcheck image (T k= sys_us= lf= fs= fh= fm= fs8= fh8= fcl= hf=), stamps each with the Mac's wall clock
(NTP-disciplined) as it arrives, and for each plan step ("off" = leave the frequency correction loop alone, "ext" = send `fcl ext`
first, "int" = send `fcl int` first, "reboot" = boot reset first) collects lines for the given seconds. A line fit through every
(Mac time, board time) pair gives the rate; serial latency adds a constant offset and noise but no slope, so first-and-last is not used.
Board times: sys_us is the SysTick (SYSOSC) time, lf is a timer counting the 32.768 kHz crystal. The chip's own counts are in fs/fh/fm."""
import argparse, math, re, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--plan", default="off:900,ext:720")
ap.add_argument("--settle", type=float, default=60.0, help="seconds dropped at the start of a step")
ap.add_argument("--log", required=True)
a = ap.parse_args()

RE = re.compile(r"^T k=(\d+) sys_us=(\d+) lf=(\d+) bs=(\d+) fs=(\d+) fh=(\d+) fm=(\d+) fs8=(\d+) fh8=(\d+) fcl=(\d) hf=(\d)")
s = serial.Serial(a.port, 115200, timeout=0.02)
s.reset_input_buffer()
out = open(a.log, "w")
buf = b""

def lines_until(t_end):
    global buf
    while time.time() < t_end:
        d = s.read(4096)
        now = time.time()
        if d:
            buf += d
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1)
                yield now, l.decode(errors="replace").strip()

def fit(x, y):
    n = len(x); mx = sum(x) / n; my = sum(y) / n
    sxx = sum((u - mx) ** 2 for u in x); sxy = sum((u - mx) * (v - my) for u, v in zip(x, y))
    b = sxy / sxx; r = [v - my - b * (u - mx) for u, v in zip(x, y)]
    se = math.sqrt(sum(e * e for e in r) / (n - 2) / sxx)
    return b, se, math.sqrt(sum(e * e for e in r) / n)

def unwrap(vals, mod):
    o = []; add = 0; last = None
    for v in vals:
        if last is not None and v < last - mod // 2: add += mod
        o.append(v + add); last = v
    return o

def mean(v): return sum(v) / len(v)

print("plan", a.plan, file=out, flush=True)
results = []
for step in a.plan.split(","):
    mode, secs = step.split(":"); secs = float(secs)
    if mode == "ext": s.write(b"fcl ext\n")
    elif mode == "int": s.write(b"fcl int\n")
    elif mode == "reboot": s.write(b"reboot\n")
    elif mode == "nofcc": s.write(b"nofcc\n")
    elif mode == "fcc": s.write(b"fcc\n")
    print("step", mode, secs, "start", time.time(), file=out, flush=True)
    t0 = time.time(); rows = []
    for now, l in lines_until(t0 + secs):
        print("%.6f %s" % (now, l), file=out, flush=True)
        m = RE.match(l)
        if m and now - t0 >= a.settle:
            rows.append((now,) + tuple(int(g) for g in m.groups()))
    if len(rows) < 20:
        print("step %s: only %d lines" % (mode, len(rows))); results.append((mode, None)); continue
    x = [r[0] for r in rows]
    sys_s = [v / 1e6 for v in unwrap([r[2] for r in rows], 2 ** 32)]
    lf_s = [v / 32768.0 for v in unwrap([r[3] for r in rows], 2 ** 32)]
    bs_s = [v * 256 / 32e6 for v in unwrap([r[4] for r in rows], 2 ** 32)]
    b_bs, se_bs, rms_bs = fit(x, bs_s)
    b_sys, se_sys, rms_sys = fit(x, sys_s)
    b_lf, se_lf, rms_lf = fit(x, lf_s)
    fs = [r[5] for r in rows]; fh = [r[6] for r in rows]; fm = [r[7] for r in rows]; fs8 = [r[8] for r in rows]; fh8 = [r[9] for r in rows]
    k = [r[1] for r in rows]; lost = (k[-1] - k[0] + 1) - len(k)
    # counts: c(N) = f/32768 * N + c0 ; two windows N=32 and N=8 give f and the offset c0
    def freq(c32, c8): return (mean(c32) - mean(c8)) / 24.0 * 32768.0
    f_s = freq(fs, fs8) if mean(fs8) else 0.0; f_h = freq(fh, fh8) if mean(fh8) else 0.0
    nominal_s = 32e6
    res = dict(mode=mode, n=len(rows), span=x[-1] - x[0], lost=lost, sys_vs_mac=b_sys, sys_se=se_sys, sys_rms_ms=rms_sys * 1e3,
               lf_vs_mac=b_lf, lf_se=se_lf, lf_rms_ms=rms_lf * 1e3, sys_vs_lf=b_sys / b_lf,
               fs32=mean(fs), fh32=mean(fh), fm32=mean(fm), fs8=mean(fs8), fh8=mean(fh8), f_sysosc_hz=f_s, f_hfclk_hz=f_h,
               fcl=rows[-1][10], hfok=rows[-1][11], bus_vs_mac=b_bs, bus_se=se_bs, bus_vs_lf=b_bs / b_lf)
    results.append((mode, res))
    print("RESULT", res, file=out, flush=True)
    print("step %-3s n=%d span=%.0fs lost=%d | SysTick/Mac %.6f (se %.1e) | LFXT timer/Mac %.6f (se %.1e) | SysTick/LFXT %.6f | bus timer/LFXT %.6f | "
          "FCC32 sysosc %.1f hfclk %.1f mclk %.1f | f_sysosc %.0f Hz (%.3f%%) f_hfclk %.0f Hz (%.4f%%) | fcl=%d" %
          (mode, len(rows), x[-1] - x[0], lost, b_sys, se_sys, b_lf, se_lf, b_sys / b_lf, b_bs / b_lf, mean(fs), mean(fh), mean(fm), f_s,
           (f_s / nominal_s - 1) * 100, f_h, (f_h / 40e6 - 1) * 100, rows[-1][10]))
print("TICKFIT DONE")
