#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Turn the bench logs into the tables of the README.   python3 summarize.py ../logs > ../logs/tables.txt"""
import glob
import os
import re
import sys

d = sys.argv[1] if len(sys.argv) > 1 else "../logs"


def blocks(path):
    """Split a bench summary into (heading, lines) blocks, one per '== ' heading or per 'nch ' run line."""
    cur, out = None, []
    for ln in open(path).read().splitlines():
        if ln.startswith("== ") or ln.startswith("# ") or ln.startswith("nch "):
            cur = [ln]; out.append(cur)
        elif cur is not None:
            cur.append(ln)
    return out


def num(rx, text, cast=float):
    m = re.search(rx, text)
    return cast(m.group(1)) if m else None


print("COST: counts of the 120 MHz clock, net of the two timer reads (base 1 count); min / mean / max, three runs")
cases = {}
for run in (1, 2, 3):
    p = os.path.join(d, "cost-run%d-summary.txt" % run)
    if not os.path.exists(p):
        continue
    case = None
    for b in blocks(p):
        if b[0].startswith("== "):
            case = b[0]; continue
        t = "\n".join(b)
        for kind in ("store", "skip"):
            m = re.search(r"scope_sample %s calls: n (\d+) .*net of timer reads \(base (\d+)\): min (\d+) mean ([\d.]+) max (\d+)" % kind, t)
            if m:
                cases.setdefault((case, kind), []).append((int(m.group(1)), int(m.group(3)), float(m.group(4)), int(m.group(5)), "RESULT: CLEAN" in t))
for (case, kind), v in sorted(cases.items(), key=lambda kv: (kv[0][0], kv[0][1])):
    print("%-110s %-5s " % (case[:110], kind) + " | ".join("n %d: %d / %.1f / %d%s" % (n, mn, mean, mx, "" if ok else " (loss)") for n, mn, mean, mx, ok in v))

print()
print("RATE: highest clean rate per channel count (3 runs of 60 s or 30 s), then pushed past it (10 s runs); 'lost' = samples missing in the ramp as a share of what the chip made")
for f in sorted(glob.glob(os.path.join(d, "rate*-summary.txt"))):
    print("--", os.path.basename(f))
    pend = None
    lines = open(f).read().splitlines()
    for i, ln in enumerate(lines):
        if ln.startswith("# "):
            print("  " + ln); continue
        m = re.search(r"frames (\d+) lost (\d+) repeated (\d+) bad-crc (\d+) skipped-bytes (\d+); samples (\d+), dropped-by-chip (\d+); ramp \(ch0[^)]*\) missing (\d+) repeated (\d+) other (\d+)", ln)
        if m:
            fr, lost, rep, crc, skp, smp, drp, miss, rpt, oth = [int(x) for x in m.groups()]
            pc = re.search(r"ch0 \((\d+), (\d+), (\d+)\)", lines[i + 1])      # channel 0 alone (the summed figure counts a second ramp twice)
            if pc:
                miss, rpt, oth = int(pc.group(1)), int(pc.group(2)), int(pc.group(3))
            head = lines[i - 1]
            secs = re.search(r"([\d.]+) s of data", head)
            res = "CLEAN" if "RESULT: CLEAN" in "\n".join(lines[i:i + 8]) else "LOSS"
            per = miss / (smp + miss) * 100 if smp + miss else 0
            print("    %-5s %s s at %s: frames %d, lost frames %d, bad CRC %d, samples %d, ramp missing %d (%.1f %%), repeated %d" % (res, secs.group(1) if secs else "?", re.search(r"([\d.]+) samples/s asked", head).group(1), fr, lost, crc, smp, miss, per, rpt))
