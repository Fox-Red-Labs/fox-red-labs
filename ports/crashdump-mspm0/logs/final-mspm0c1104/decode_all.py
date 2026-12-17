#!/usr/bin/env python3
"""Decode every CD1 record in faults-<tag>-run<N>.txt against the right ELF and a wrong ELF (the other build). Host only."""
import re, subprocess, sys, os
F = os.path.dirname(os.path.abspath(__file__)); B = os.path.join(F, "../../out-final-mspm0c1104/build/mspm0c1104")
dec = os.path.join(F, "../../host/crashdump_decode.py")
tags = {"default": "small", "small": "default"}
out = open(F + "/decode-all.txt", "w"); n = {"ok": 0, "ref": 0, "tot": 0}
for tag, wrong in tags.items():
    right = f"{B}/crashdump-{tag}/crashdump-{tag}.out"; bad = f"{B}/crashdump-{wrong}/crashdump-{wrong}.out"
    for run in (1, 2, 3):
        txt = open(f"{F}/faults-{tag}-run{run}.txt").read()
        for blk in txt.split("\n--\n"):
            m = re.search(r"^run \d fault (\d) ", blk); c = re.search(r"CD1:[0-9a-f]+", blk)
            if not (m and c): continue
            for label, elf in (("RIGHT", right), ("WRONG", bad)):
                r = subprocess.run([sys.executable, dec, "--elf", elf, c.group(0)], capture_output=True, text=True)
                out.write(f"=== {tag} run{run} fault{m.group(1)} {label} exit={r.returncode}\n{r.stdout}{r.stderr}\n")
                if label == "RIGHT": n["ok"] += r.returncode == 0
                else:
                    n["tot"] += 1; n["ref"] += (r.returncode == 3 and not re.search(r"fault_|main|crashdump_soft", r.stdout))
    print(tag, n); 
