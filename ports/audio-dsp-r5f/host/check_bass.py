#!/usr/bin/env python3
"""check_bass.py <log-or-host-output>: compare the bassmgmt51 dump (6 channels x 256) with a double-precision reference. Input: LCG seed 555, same generator as bench_mix.c."""
import sys, struct, math
import numpy as np
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from logparse import parse, f32
T, OUT, other = parse(sys.argv[1])
y = f32(OUT["bassmgmt51"]).reshape(6, 256).astype(np.float64)
rs = 555
def rnd():
    global rs
    rs = (rs * 1664525 + 1013904223) & 0xFFFFFFFF
    return ((rs >> 8) - 8388608) / 16777216.0
x = np.array([[rnd() for n in range(256)] for c in range(6)])
def bw2(fc, hi):
    w = 2 * math.pi * fc / 48000; cw = math.cos(w); sw = math.sin(w); al = sw / (2 * 0.70710678)
    a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al
    b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2] if hi else [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
    return [v / a0 for v in b], a1 / a0, a2 / a0
def filt(sig, hi):
    for _ in range(2):
        b, a1, a2 = bw2(80.0, hi); o = np.zeros_like(sig); x1 = x2 = y1 = y2 = 0.0
        for n, v in enumerate(sig):
            yv = b[0] * v + b[1] * x1 + b[2] * x2 - a1 * y1 - a2 * y2; x2, x1, y2, y1 = x1, v, y1, yv; o[n] = yv
        sig = o
    return sig
ref = np.zeros((6, 256)); ref[5] = x[5]
for c in range(5):
    ref[c] = filt(x[c], 1); ref[5] += filt(x[c], 0)
pk = np.abs(ref).max()
err = np.abs(y - ref).max()
print("bassmgmt51 max error %.3e, peak %.3f, error over peak %.3e %s" % (err, pk, err / pk, "PASS" if err / pk < 1e-4 else "FAIL"))
