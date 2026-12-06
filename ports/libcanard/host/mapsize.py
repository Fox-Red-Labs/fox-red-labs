#!/usr/bin/env python3
"""Flash and RAM per source file from a TI Arm Clang linker map.   python3 mapsize.py <image.map> [--json]
Flash = .intvecs + .text + .rodata + .cinit (and the .data load image, counted once under .cinit); RAM = .bss + .data + .stack.
Input sections are grouped by object file; members of an archive (libc.a, driverlib.a, libclang_rt.builtins.a) are grouped by archive."""
import re, sys, json
rows = {}
cur = None
last = "?"
started = False
for line in open(sys.argv[1], errors="replace"):
    if line.startswith("SECTION ALLOCATION MAP"):
        started = True
        continue
    if not started:
        continue
    if line.startswith("GLOBAL SYMBOLS") or line.startswith("SEGMENT ALLOCATION MAP") or line.startswith("MODULE SUMMARY"):
        break
    m = re.match(r"^(\.\S+)\s+\d+\s+[0-9a-f]{8}\s+([0-9a-f]{8})", line)
    if m:
        cur = m.group(1)
        continue
    if cur is None:
        continue
    m = re.match(r"^\s+[0-9a-f]{8}\s+([0-9a-f]{8})\s+(.*)$", line)
    if not m:
        continue
    size, rest = int(m.group(1), 16), m.group(2)
    if "--HOLE--" in rest:
        continue
    g = re.match(r"^(\S+)\s*:\s*\S+\s+\(", rest)         # archive : member (section)
    c = re.match(r"^:\s*\S+\s+\(", rest)                 # ": member (section)": another member of the archive named on the line above
    o = re.match(r"^(\S+)\s+\(", rest)                    # object (section)
    if g:
        last = g.group(1)
    name = last if c else g.group(1) if g else (o.group(1) if o else ("(linker tables)" if cur == ".cinit" else rest.split()[0] if rest.split() else "?"))
    kind = "flash" if cur in (".intvecs", ".text", ".rodata", ".cinit") else "ram" if cur in (".bss", ".data", ".stack") else None
    if kind is None:
        continue
    r = rows.setdefault(name, {"flash": 0, "ram": 0})
    r[kind] += size
tot = {"flash": sum(r["flash"] for r in rows.values()), "ram": sum(r["ram"] for r in rows.values())}
if "--json" in sys.argv:
    print(json.dumps({"rows": rows, "total": tot}, indent=1))
else:
    print(f"{'file':32s} {'flash B':>9s} {'RAM B':>9s}")
    for k, r in sorted(rows.items(), key=lambda kv: -(kv[1]["flash"] + kv[1]["ram"])):
        print(f"{k:32s} {r['flash']:9d} {r['ram']:9d}")
    print(f"{'total':32s} {tot['flash']:9d} {tot['ram']:9d}")
