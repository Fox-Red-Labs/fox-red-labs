#!/usr/bin/env python3
"""symbolize.py <map file> <openocd dump>: print the msp value and every word of the dump that points into code, with its function"""
import re, sys
syms = []
for l in open(sys.argv[1]):
    m = re.match(r'\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(\S+)\s+\((\.text\.\S+)\)', l)
    if m: syms.append((int(m.group(1), 16), int(m.group(2), 16), m.group(3), m.group(4)))
def look(a):
    for s, n, o, t in syms:
        if s <= (a & ~1) < s + n: return "%s %s" % (o, t)
msp = None
for l in open(sys.argv[2]):
    m = re.match(r'msp \(/32\): 0x([0-9a-f]+)', l)
    if m: msp = int(m.group(1), 16); print("msp = 0x%x" % msp)
    m = re.match(r'(0x[0-9a-f]{8}): (.*)', l)
    if m:
        a = int(m.group(1), 16)
        for i, w in enumerate(m.group(2).split()):
            v = int(w, 16); addr = a + 4 * i
            if 0x100 < v < 0x10000 and (v & 1) and look(v) and (msp is None or addr >= msp):
                print("  [0x%x] %08x  %s" % (addr, v, look(v)))

if msp is not None:
    words = {}
    for l in open(sys.argv[2]):
        m = re.match(r'(0x[0-9a-f]{8}): (.*)', l)
        if m:
            a = int(m.group(1), 16)
            for i, w in enumerate(m.group(2).split()): words[a + 4 * i] = int(w, 16)
    if msp in words and msp + 0x1c in words:
        print("exception frame at msp: r0=%08x r1=%08x r2=%08x r3=%08x r12=%08x lr=%08x pc=%08x xpsr=%08x" % tuple(words[msp + 4 * i] for i in range(8)))
        print("  pc in:", look(words[msp + 0x18]), "| lr in:", look(words[msp + 0x14]))
