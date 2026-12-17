#!/usr/bin/env python3
"""Reads one captured run (logs/rtN.txt) of the ChibiOS RT test suite and prints pass counts and the benchmark scores.
  python3 host/parse_rt.py logs/rt1.txt            (prints a RESULT line and one BENCH line per benchmark; exit status 0 when every test case is SUCCESS)"""
import re, sys

txt = open(sys.argv[1]).read().splitlines()
ok = bad = 0
cases = []
cur = None
bench = {}
for l in txt:
    l = re.sub(r"^\s*\d+\.\d+ ", "", l)
    m = re.match(r"--- Test Case (\d+\.\d+) \((.*)\)", l)
    if m:
        cur = (m.group(1), m.group(2))
        continue
    m = re.match(r"--- Result: (SUCCESS|FAILURE)", l)
    if m and cur:
        if m.group(1) == "SUCCESS": ok += 1
        else: bad += 1
        cases.append((cur[0], m.group(1)))
        continue
    m = re.match(r"--- Score : (\d+) ([^,]+)(?:, (\d+) (.*))?", l)
    if m and cur:
        bench[cur[0]] = (cur[1], int(m.group(1)), m.group(2).strip(), (int(m.group(3)), m.group(4).strip()) if m.group(3) else None)
final = [l for l in txt if "Final result" in l]
done = [l for l in txt if "CHIBIOS RT SUITE DONE" in l]
print("RESULT test_cases=%d success=%d failure=%d final=%s %s" % (ok + bad, ok, bad,
      final[0].split(":")[-1].strip() if final else "none", done[0].split()[-1] if done else "nodone"))
# sequences 1..12 each (RT test suite has sequences 1 to 12; 11 is the "Dynamic APIs" sequence in the published reports)
for k in sorted(bench, key=lambda x: tuple(map(int, x.split(".")))):
    n, v, unit, extra = bench[k]
    print("BENCH %s %s: %d %s%s" % (k, n, v, unit, (", %d %s" % extra) if extra else ""))
sys.exit(0 if bad == 0 and ok > 0 and final and "SUCCESS" in final[0] else 1)
