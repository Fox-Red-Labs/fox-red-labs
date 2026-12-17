#!/usr/bin/env python3
"""Read a powerloss.py --trace file: time from each reset to the READY line it led to, and READY numbers the host never saw.
  python3 trace_stats.py logs/trace-mixed.txt"""
import re, ast, statistics, bisect, sys
ev = []
for l in open(sys.argv[1]):
    p = l.rstrip("\n").split(" ", 2)
    ev.append((float(p[0]), p[1], ast.literal_eval(p[2]) if len(p) > 2 else b""))
rs = [e[0] for e in ev if e[1] == "RESET"]
txt = ""; marks = []
for t, k, d in ev:
    if k == "RX": txt += d.decode("latin1"); marks.append((t, len(txt)))
lat = []; nums = []
for m in re.finditer(r"READY boot=(\d+)", txt):
    tt = next(t for t, n in marks if n > m.end() - 1); i = bisect.bisect(rs, tt) - 1
    if i >= 0: lat.append((tt - rs[i]) * 1000); nums.append(int(m.group(1)))
print(f"resets {len(rs)}, READY lines {len(nums)}, reset to READY ms: min {min(lat):.0f} median {statistics.median(lat):.0f} max {max(lat):.0f}")
print("READY numbers never seen (an unseen boot committed its counter):", sum(b - a - 1 for a, b in zip(nums, nums[1:]) if b > a + 1))
