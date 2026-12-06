#!/usr/bin/env python3
"""Read the board logs, the Mac reference log and the map file; print a table of medians and write RESULTS-ROWS.csv.  python3 ports/sqlite/host/rows.py"""
import csv, os, re, statistics as S
H = os.path.dirname(os.path.abspath(__file__)); P = os.path.join(H, ".."); L = os.path.join(P, "logs")
def timed(path):
    d = {}
    for l in open(path):
        m = re.match(r"PASS T:(.+?)\s+(\d+) us", l)
        if m: d[m.group(1).strip()] = int(m.group(2))
    return d
boards = [timed(os.path.join(L, "proof-run%d.txt" % i)) for i in (1, 2, 3)]
mac = timed(os.path.join(L, "ref-run.txt"))
# the log cuts labels at 52 characters, so match on that prefix
keys = list(boards[0])
passes = [int(re.search(r"RESULT (\d+) of (\d+)", open(os.path.join(L, "proof-run%d.txt" % i)).read()).group(1)) for i in (1, 2, 3)]
tot = int(re.search(r"RESULT \d+ of (\d+)", open(os.path.join(L, "proof-run1.txt")).read()).group(1))
print("passes", passes, "of", tot)
out = []
for k in keys:
    v = [b[k] for b in boards]; m = mac.get(k)
    print("%-52s board %9d us (%d..%d)  mac %6s  ratio %s" % (k, S.median(v), min(v), max(v), m, "%.0f" % (S.median(v) / m) if m else "-"))
