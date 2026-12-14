#!/usr/bin/env python3
"""symdiff.py <cmdline.out> <ccs.out>: symbols whose size differs between two images (TI Arm Clang tiarmnm)."""
import subprocess, sys
nm = "/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS/bin/tiarmnm"
def syms(img):
    d = {}
    for l in subprocess.run([nm, "-S", "-t", "d", img], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) == 4: d[p[3]] = int(p[1])
    return d
a, b = syms(sys.argv[1]), syms(sys.argv[2])
print("symbols: command line %d, CCS %d" % (len(a), len(b)))
for k in sorted(set(a) | set(b), key=lambda k: -abs(b.get(k, 0) - a.get(k, 0))):
    if a.get(k, 0) != b.get(k, 0): print("%-24s command line %5d  CCS %5d" % (k, a.get(k, 0), b.get(k, 0)))
