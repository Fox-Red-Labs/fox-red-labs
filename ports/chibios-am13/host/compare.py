#!/usr/bin/env python3
"""Compares the benchmark lines of one captured run with ChibiOS's published report for an STM32G4 (Cortex-M4F, 170 MHz, GCC 14.2, tickless).
  python3 host/compare.py logs/rt1.txt ../../third-party/chibios/doc/quality/rt/unittest/rt-stm32g4-170mhz-gcc-fpu.txt 200 170
Prints one line per benchmark: the score here, the published score, and both per MHz."""
import re, sys

def scores(path):
    cur = None; d = {}
    for l in open(path):
        l = re.sub(r"^\s*\d+\.\d+ ", "", l.rstrip())
        m = re.match(r"--- Test Case (\d+\.\d+) \((.*)\)", l)
        if m: cur = (m.group(1), m.group(2)); continue
        m = re.match(r"--- Score : (\d+) ([^,]+)", l)
        if m and cur: d[cur] = (int(m.group(1)), m.group(2).strip())
    return d
a = scores(sys.argv[1]); b = scores(sys.argv[2]); fa = float(sys.argv[3]); fb = float(sys.argv[4])
for k in sorted(a, key=lambda x: tuple(map(int, x[0].split(".")))):
    if k in b:
        va, u = a[k]; vb, _ = b[k]
        print("%-5s %-45s %10d %-15s | %10d | per MHz %9.0f vs %9.0f | ratio %.2f" % (k[0], k[1], va, u, vb, va / fa, vb / fb, (va / fa) / (vb / fb)))
