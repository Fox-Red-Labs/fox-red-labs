#!/usr/bin/env python3
"""Reads run logs of test/tim_adc_routes_check.c and grades the first complete round after the flash marker (the capture opens before the flash, so the lines above the
marker are the image that was on the board before, often this same test).
  check_tim_adc_routes.py <log>...        prints each round's TAR lines and 'N of N'; exit status 0 when every log has a round with no FAIL
A round is good only when each of the checks C1 to C15 appears exactly once with a status of PASS, FAIL or SKIP, and its "TAR DONE pass= fail= skip=" line agrees with the counts."""
import re, sys
NCHECK = 15
bad = 0
for path in sys.argv[1:]:
    t = open(path, errors="replace").read()
    from logcut import cut_index
    ci = cut_index(t.splitlines())
    i = -1 if ci is None else sum(len(x) + 1 for x in t.splitlines(True)[:ci])
    if i < 0:       # without the marker the log cannot tell this image's round from the previous image's
        print(f"{path}: no flash marker line, cannot tell this run's round from the previous image's"); bad = 1; continue
    t = t[t.find("\n", i) + 1:]
    lines = [re.sub(r"^\[ *[0-9.]+\] ", "", l) for l in t.splitlines()]
    start = next((k for k, l in enumerate(lines) if re.search(r"TAR C1 ", l)), None)
    end = next((k for k in range(start or 0, len(lines)) if "TAR DONE" in lines[k]), None)
    if start is None or end is None:
        print(f"{path}: no complete round"); bad = 1; continue
    rnd = [l[l.index("TAR"):] for l in lines[start:end + 1] if "TAR " in l]
    res = [l for l in rnd if re.match(r"TAR C\d+ ", l)]
    ids = [int(re.match(r"TAR C(\d+) ", l).group(1)) for l in res]
    stat = [(re.match(r"TAR C\d+ \S+ (\S+)", l) or [None, ""])[1] for l in res]
    problems = []
    for n in range(1, NCHECK + 1):
        if ids.count(n) != 1: problems.append(f"C{n} appears {ids.count(n)} times")
    problems += [f"C{i} has the status '{s_}'" for i, s_ in zip(ids, stat) if s_ not in ("PASS", "FAIL", "SKIP")]
    problems += [f"C{i} is not one of C1 to C{NCHECK}" for i in ids if not 1 <= i <= NCHECK]
    npass, nskip, nfail = stat.count("PASS"), stat.count("SKIP"), stat.count("FAIL")
    m = re.search(r"TAR DONE pass=(\d+) fail=(\d+) skip=(\d+)", rnd[-1])
    if not m: problems.append("the TAR DONE line has no pass=, fail=, skip= totals")
    elif (int(m.group(1)), int(m.group(2)), int(m.group(3))) != (npass, nfail, nskip):
        problems.append(f"TAR DONE says pass={m.group(1)} fail={m.group(2)} skip={m.group(3)}, the lines count {npass}, {nfail}, {nskip}")
    print(f"{path}: {npass} of {len(res) - nskip} pass" + (f", {nskip} skipped" if nskip else "") + (f", {nfail} FAIL" if nfail else "") + (" - BAD ROUND: " + "; ".join(problems) if problems else ""))
    for l in rnd: print("   " + l)
    bad |= nfail > 0 or bool(problems)
sys.exit(bad)
