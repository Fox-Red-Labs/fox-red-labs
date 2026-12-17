#!/usr/bin/env python3
"""Total the TEST lines of the kept run logs: per image and test, reads and wrong reads over 3 runs. Usage: summarize.py logs/run-*.txt"""
import re, sys, collections
tot = collections.defaultdict(lambda: [0, 0, 0])   # (image,test) -> reads, bad, rounds
for f in sorted(sys.argv[1:]):
    img = re.search(r"run-(\w+)-\d", f).group(1)
    started = False   # a log starts with the tail of a round that began before the reset: count from the banner on
    for l in open(f, errors="replace"):
        if "IOMUX-PROBE" in l: started = True
        if not started: continue
        m = re.search(r"TEST (\S+) reads=(\d+) bad=(\d+)", l)
        if m:
            t = tot[(img, m.group(1))]; t[0] += int(m.group(2)); t[1] += int(m.group(3)); t[2] += 1
for (img, t), (r, b, n) in sorted(tot.items()):
    print("%-6s %-20s rounds=%2d counted_reads=%11d wrong=%d" % (img, t, n, r, b))
