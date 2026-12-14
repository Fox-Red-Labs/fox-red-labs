#!/usr/bin/env python3
"""Counts the self-test rows of console logs on the LP-EM-CC2755P10, one summary line per log.
  check_selftest.py <log>...
Each log starts with lines of the program that ran before and may hold several boots (the IWDG row ends a boot with a reset). The first complete boot is the one
from the first BOOT line that has a DONE line after it. The IWDG row (T20) passes when a second BOOT line follows the "T20 iwdg.armed" line within 3 s of host time.
Prints: PASS/FAIL/SKIP counts, the FAIL and SKIP rows, and the IWDG result. Exit 1 when a log has no complete boot, a FAIL row or an IWDG FAIL."""
import re, sys
bad = False
for path in sys.argv[1:]:
    rows = [l.rstrip("\n") for l in open(path, errors="replace")]
    ts = lambda l: float(re.match(r"^\[\s*([\d.]+)\]", l).group(1)) if re.match(r"^\[\s*([\d.]+)\]", l) else None
    boots = [i for i, l in enumerate(rows) if "BOOT selftest" in l]
    first = None
    for b in boots:
        d = next((i for i in range(b, len(rows)) if " DONE " in rows[i] or rows[i].endswith("DONE") or "] DONE " in rows[i]), None)
        if d is not None:
            b = max(i for i in boots if i <= d)           # the boot that printed the DONE line (earlier BOOT lines are the flash tool's resets)
            first = (b, d); break
    if not first: print(f"{path}: NO COMPLETE BOOT"); bad = True; continue
    b, d = first; seg = rows[b:d + 1]
    res = {"PASS": [], "FAIL": [], "SKIP": []}
    for l in seg:
        m = re.search(r"\] (T\d+) (\S+) (PASS|FAIL|SKIP)\b(.*)", l)
        if m: res[m.group(3)].append((m.group(1), m.group(2), m.group(4).strip()))
    iw = "no T20 line"
    t20 = next((i for i in range(d, len(rows)) if "T20 iwdg.armed" in rows[i]), None)
    if t20 is not None:
        nb = next((i for i in range(t20 + 1, len(rows)) if "BOOT selftest" in rows[i]), None)
        if nb is None: iw = "FAIL no second BOOT"
        else:
            a_, b_ = ts(rows[nb]), ts(rows[t20])
            if a_ is None or b_ is None: iw = "FAIL no timestamp on the BOOT or T20 line"
            else:
                dt = a_ - b_; iw = f"{'PASS' if dt <= 3.0 else 'FAIL'} second BOOT {dt:.2f} s after the line"
    print(f"{path}: PASS {len(res['PASS'])} FAIL {len(res['FAIL'])} SKIP {len(res['SKIP'])}; T20 iwdg {iw}")
    if res["FAIL"] or iw.startswith("FAIL"): bad = True
    for k in ("FAIL", "SKIP"):
        for r in res[k]: print(f"   {k} {r[0]} {r[1]} {r[2][:100]}")
sys.exit(1 if bad else 0)
