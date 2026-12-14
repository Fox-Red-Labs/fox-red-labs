#!/usr/bin/env python3
"""Start-line gate for programs that print only at start: the rows the NEW image printed (examples/logcut.py's cut) must hold the expected lines.
  check_start_lines.py <log> <min count>:<regex> [<min count>:<regex> ...]    e.g. 1:'BSP trace open' 5:'BSP_LED_Toggle'
Prints one line per log; exit status 1 when a log cannot be judged (no marker, nothing after the cut) or a pattern has fewer matches than its minimum."""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logcut import only_new_image, Verdict
V = Verdict()
path, want = sys.argv[1], sys.argv[2:]
rows = only_new_image(V, path, [l.rstrip("\n") for l in open(path, errors="replace")])
if rows is not None:
    got = []
    for w in want:
        n, rx = w.split(":", 1)
        c = sum(bool(re.search(rx, l)) for l in rows)
        got.append((c >= int(n), f"{c} x /{rx}/ (want {n})"))
    print(f"{path}: {V(all(g[0] for g in got))} start lines: " + ", ".join(g[1] for g in got))
V.exit()
