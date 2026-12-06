#!/usr/bin/env python3
"""Per-source flash and RAM from a linker map: python3 host/breakdown.py out/<rung>/easylogger.map [more maps] > logs/size-breakdown.txt
Groups input sections by the object (or library) they came from. Flash = sections at 0x0000_0000..; RAM = 0x2000_0000.. (stack reservation shown apart)."""
import re, sys, collections
def parse(path):
    flash = collections.Counter(); ram = collections.Counter(); cur = None; lib = None; inalloc = False
    for ln in open(path):
        if ln.startswith("SECTION ALLOCATION MAP"): inalloc = True; continue
        if ln.startswith("GLOBAL SYMBOLS") or ln.startswith("SEGMENT") and inalloc and "SECTION" not in ln: pass
        if not inalloc: continue
        m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(\S+)\s*:\s*(\S+)\s*(\((\S+)\))?", ln)
        if m: lib = m.group(3); name = lib + ":" + m.group(4); a = int(m.group(1), 16); n = int(m.group(2), 16); sec = m.group(6) or ""
        else:
            m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+:\s*(\S+)\s*(\((\S+)\))?", ln)
            if m and lib: name = lib + ":" + m.group(3); a = int(m.group(1), 16); n = int(m.group(2), 16); sec = m.group(5) or ""
            else:
                m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(\S+\.(?:obj|o|a))\s*\((\S+)\)", ln)
                if not m: continue
                lib = None; name = m.group(3); a = int(m.group(1), 16); n = int(m.group(2), 16); sec = m.group(4)
        if a >= 0x20000000:
            if ".stack" in sec: continue
            ram[name] += n
        elif a < 0x10000: flash[name] += n
    return flash, ram
for p in sys.argv[1:]:
    fl, rm = parse(p)
    print(f"== {p}")
    print(f"{'source':<44}{'flash B':>9}{'RAM B':>8}")
    for k in sorted(set(fl) | set(rm), key=lambda k: -(fl[k] + rm[k])):
        if fl[k] + rm[k] >= 16: print(f"{k:<44}{fl[k]:>9}{rm[k]:>8}")
    print(f"{'total (listed)':<44}{sum(fl.values()):>9}{sum(rm.values()):>8}\n")
