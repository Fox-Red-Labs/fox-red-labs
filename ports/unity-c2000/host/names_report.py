#!/usr/bin/env python3
"""names_report.py <run log> [<run log> ...]: one block per log. Prints Unity's summary line and every test whose result
does not match its name (test_PASS_* must PASS, test_FAIL_* must FAIL, test_IGN_* must IGNORE). Used for the width rungs."""
import re, sys
R = re.compile(r"^(?:.*/)?([^:/]+):(\d+):(\w+):(PASS|FAIL|IGNORE)\b(.*)$")
for path in sys.argv[1:]:
    res = {}; summ = ""
    for l in open(path, errors="replace").read().replace("\r", "").split("\n"):
        m = R.match(l)
        if m: res[m.group(3)] = (m.group(4), m.group(5).strip())
        if re.match(r"^\d+ Tests \d+ Failures \d+ Ignored", l): summ = l.strip()
    bad = [(n, v) for n, v in res.items() if v[0] != {"PASS": "PASS", "FAIL": "FAIL", "IGN": "IGNORE"}.get(n.split("_")[1])]
    print("%s: %s; %d tests differ from their names%s" % (path, summ or "NO SUMMARY", len(bad), ":" if bad else ""))
    for n, v in bad: print("  %s gave %s %s" % (n, v[0], v[1][:90]))
