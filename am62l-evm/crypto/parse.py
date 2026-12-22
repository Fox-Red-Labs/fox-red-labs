#!/usr/bin/env python3
"""Mac side. Summarise the tcrypt logs in logs/: MB/s per driver, algorithm, direction, key size and block size,
min/median/max over the passes, and cycles per byte at the A53 clock (1250 MHz, scaling_cur_freq in logs/cpu.txt).
usage: parse.py [--csv]"""
import re, glob, statistics, sys, os
os.chdir(os.path.dirname(os.path.abspath(__file__)))
MHZ = 1250
rows = {}
for f in sorted(glob.glob('logs/tcrypt-*-r[0-9]-*.txt')):
    cur = None
    for line in open(f, errors='replace'):
        m = re.search(r'testing speed of (?:async )?(\S+) \((\S+)\)(?: (encryption|decryption))?', line)
        if m: cur = (m.group(2), m.group(1), m.group(3) or 'hash'); continue
        if not cur: continue
        m = re.search(r'\((\d+) bit key, (\d+) byte blocks\): (\d+) operations in (\d+) seconds \((\d+) bytes\)', line)
        if m:
            k, bs, ops, s, by = map(int, m.groups()); rows.setdefault(cur + (k, bs), []).append(by / s / 1e6); continue
        m = re.search(r'\(\s*(\d+) byte blocks,\s*(\d+) bytes per update,\s*(\d+) updates\):\s*(\d+) opers/sec,\s*(\d+) bytes/sec', line)
        if m:
            bs, pu, nu, ops, bps = map(int, m.groups())
            if pu == bs: rows.setdefault(cur + (0, bs), []).append(bps / 1e6)
out = []
for key, v in sorted(rows.items()):
    drv, alg, d, k, bs = key; med = statistics.median(v)
    out.append((drv, alg, d, k, bs, len(v), min(v), med, max(v), MHZ / med if med else None))
if '--csv' in sys.argv:
    print('driver,alg,dir,key_bits,block,passes,MBps_min,MBps_med,MBps_max,cpb_med')
    for r in out: print(','.join(str(round(x, 3)) if isinstance(x, float) else str(x) for x in r))
else:
    for r in out:
        if r[4] in (1024, 4096, 8192, 16) and r[3] in (0, 128):
            print(f"{r[0]:22} {r[1]:18} {r[2]:10} k{r[3]:<3} {r[4]:>5} B  n={r[5]}  {r[7]:8.2f} MB/s ({r[6]:.2f}-{r[8]:.2f})  {r[9]:.2f} c/B")
