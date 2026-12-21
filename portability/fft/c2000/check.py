#!/usr/bin/env python3
"""Check the FFT results read off the board against numpy's double-precision FFT of the same signal.
   check.py <build folder>. The signal is rebuilt here from the formula in main.c (in double)."""
import json, sys, numpy as np
def sig(n):
    t = np.arange(n) / n
    re = np.sin(2*np.pi*5*t) + 0.5*np.cos(2*np.pi*37*t) + np.where(np.arange(n) < n//3, 0.25, -0.25)
    return re, 0.3*np.sin(2*np.pi*11*t)
d = sys.argv[1]
for n in (256, 1024):
    re, im = sig(n)
    ref = np.fft.fft(re + 1j*im)
    a = np.array(json.load(open(f"{d}/cfft{n}.json"))); got = a[0::2] + 1j*a[1::2]
    e = np.max(np.abs(got - ref)); print(f"CFFT {n}: max abs error {e:.2e}, peak magnitude {np.max(np.abs(ref)):.1f}, relative {e/np.max(np.abs(ref)):.1e}")
    ref = np.fft.rfft(re)            # TI RFFT_f32 output: re[0..N/2], then im[N/2-1..1] (in reverse)
    a = np.array(json.load(open(f"{d}/rfft{n}.json")))
    got = np.zeros(n//2 + 1, complex); got.real = a[:n//2 + 1]
    got.imag[1:n//2] = a[n-1:n//2:-1]
    e = np.max(np.abs(got - ref)); print(f"RFFT {n}: max abs error {e:.2e}, peak magnitude {np.max(np.abs(ref)):.1f}, relative {e/np.max(np.abs(ref)):.1e}")
