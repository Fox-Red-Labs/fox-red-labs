#!/usr/bin/env python3
"""Re-grade saved logs and update the benchmark/test fields of their JSON files, keeping the clock fit (which needs host timestamps) as it was.
  python3 ports/wolfssl-mspm33/host/regrade.py logs/<name>-run*.txt"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import run
for f in sys.argv[1:]:
    j = f[:-4] + ".json"; old = json.load(open(j)) if os.path.exists(j) else {}
    new = run.grade(open(f, errors="replace").read())
    for k in ("clock", "seconds"):
        if k in old: new[k] = old[k]
    json.dump(new, open(j, "w"), indent=1, sort_keys=True); print(j, new["ok"], len(new["bench"]))
