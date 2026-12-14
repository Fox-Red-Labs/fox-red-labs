#!/usr/bin/env python3
"""Reads meter proof logs and prints one result line each.
  sleeping run (meter_sleep-*): every wake's pulse total within 1 of the expected total (wake x 500 ms x rate), 20 wakes, wake spacing from the host clock
  counting run (meter_count*-*): every wake's hardware total equal to the generator interrupt's own count, 20 wakes"""
import re, sys, statistics
for path in sys.argv[1:]:
    rows = [l.rstrip("\n") for l in open(path, errors="replace")]
    best = []
    cur = []
    for l in rows:
        m = re.match(r"^\[\s*([\d.]+)\] METER wake=(\d+) total=(\d+) (expect|gen)=(\d+)", l)
        if m:
            k = int(m.group(2))
            if k == 1: cur = []
            cur.append((float(m.group(1)), k, int(m.group(3)), int(m.group(5))))
            if len(cur) > len(best): best = list(cur)
    if len(best) < 20: print(f"{path}: FAIL only {len(best)} wakes"); continue
    d = [t[2] - t[3] for t in best[:20]]
    gaps = [b[0] - a[0] for a, b in zip(best, best[1:20])]
    if "meter_sleep" in path:
        ok = all(abs(x) <= 1 for x in d)
        print(f"{path}: {'PASS' if ok else 'FAIL'} 20 wakes, total minus expected from {min(d)} to {max(d)}, last total {best[19][2]}, wake spacing mean {statistics.mean(gaps):.3f} s")
    else:
        ok = all(x == 0 for x in d)
        print(f"{path}: {'PASS' if ok else 'FAIL'} 20 wakes, hardware total minus generator count from {min(d)} to {max(d)}, last total {best[19][2]}, generator count {best[19][3]}")
