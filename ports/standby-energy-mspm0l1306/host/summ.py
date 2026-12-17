#!/usr/bin/env python3
"""Mean, standard deviation, min and max of an etcap.py CSV after dropping the first 5 s. Usage: summ.py file.csv label"""
import csv, statistics, sys

rows = list(csv.DictReader(open(sys.argv[1])))
vals = [float(r["current_mA"]) for r in rows if float(r["t_ms"]) >= 5000.0]
m = statistics.fmean(vals)
print(f"{sys.argv[2]}: n={len(vals)} mean={m:.4f} mA sd={statistics.pstdev(vals):.4f} min={min(vals):.3f} max={max(vals):.3f}")
