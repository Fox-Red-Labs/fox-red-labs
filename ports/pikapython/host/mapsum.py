#!/usr/bin/env python3
"""Sum flash use per object file and list the biggest pieces from a TI linker map. usage: mapsum.py file.map [N]"""
import re, sys, collections
n = int(sys.argv[2]) if len(sys.argv) > 2 else 25
per = collections.Counter(); sec = collections.Counter(); big = []
cur = None; on = False
for l in open(sys.argv[1], errors="replace"):
    if "SECTION ALLOCATION MAP" in l: on = True; continue
    if not on: continue
    if l.startswith("GLOBAL SYMBOLS") or "LINKER GENERATED" in l: break
    m = re.match(r"^(\.\S+)\s+\d+\s+([0-9a-f]{8})\s+([0-9a-f]{8})", l)
    if m: cur = m.group(1); sec[cur] += int(m.group(3), 16); continue
    m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(.+?)\s+\((\S+)\)\s*$", l)
    if m and cur in (".text", ".const", ".rodata", ".cinit"):
        ln = int(m.group(2), 16); who = m.group(3).replace(" : ", ":")
        per[who] += ln; big.append((ln, who, m.group(4)))
for k, v in sec.most_common(): print(f"{k:10s}{v:8d}")
print("--- flash by object (code + constants) ---")
for k, v in per.most_common(n): print(f"{v:8d}  {k}")
print("--- biggest pieces ---")
for ln, w, s in sorted(big, reverse=True)[:n]: print(f"{ln:8d}  {w}  {s}")
