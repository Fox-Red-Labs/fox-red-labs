#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Count samples before and after the trigger in each capture of a scope_read.py --csv file.
   python3 trigger_lengths.py trig1.csv [trig2.csv ...]"""
import csv
import sys

for path in sys.argv[1:]:
    caps = {}
    with open(path) as fh:
        for row in csv.DictReader(fh):
            caps.setdefault(row["capture"], []).append(int(row["from_trigger"]))
    pre = [-min(v) for v in caps.values()]
    post = {max(v) for v in caps.values()}
    rows = {len(v) for v in caps.values()}
    print("%s: %d captures, samples before the trigger %d to %d, after it %s, rows per capture %s"
          % (path.split("/")[-1], len(caps), min(pre), max(pre), sorted(post), sorted(rows)))
