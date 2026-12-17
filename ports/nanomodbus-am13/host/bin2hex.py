#!/usr/bin/env python3
"""bin2hex.py <main-flash.bin> <out.hex>: Intel HEX file of a flash image that starts at address 0 (for DSLite, which attaches while the image runs)."""
import sys
d = open(sys.argv[1], "rb").read()
out = []
def rec(addr, t, data):
    b = bytes([len(data), addr >> 8 & 255, addr & 255, t]) + bytes(data)
    return ":" + b.hex().upper() + "%02X" % ((-sum(b)) & 255)
for base in range(0, len(d), 65536):
    out.append(rec(0, 4, [base >> 24 & 255, base >> 16 & 255]))
    for o in range(base, min(base + 65536, len(d)), 32):
        out.append(rec(o - base, 0, d[o:o + 32]))
out.append(":00000001FF")
open(sys.argv[2], "w").write("\n".join(out) + "\n")
