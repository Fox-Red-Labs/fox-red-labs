#!/usr/bin/env python3
"""Read a TI Arm Clang linker map and print sizes by owner.
  map_sizes.py unity.map --static     bytes of RAM that are not stack (for the stack sizing in build.sh)
  map_sizes.py unity.map [--suite NAME]   flash and RAM by owner: unity (the framework), suite (tests and runner),
                                          board (our layer, SysConfig code, DriverLib, startup), libs (C library and compiler runtime)
Checked 2026-12-20: the flash total equals the "text" column of `tiarmsize` for the same .out (15,320 and 15,184 for the C1104 lean suite_assert
images). An earlier version skipped rows that start with ":" (a library member under the previous row's library) and read 22 bytes low.
Output is one line per owner, 'owner flash=N ram=N', then totals. The stack is counted in RAM as one line."""
import re, sys
text = open(sys.argv[1]).read()
suite = sys.argv[sys.argv.index("--suite") + 1] if "--suite" in sys.argv else "suite"
alloc = text.split("SECTION ALLOCATION MAP", 1)[-1].split("MODULE SUMMARY", 1)[0]
cur = None
rows = []   # (region, owner, size, secname)
lib = None
for line in alloc.split("\n"):
    m = re.match(r"^(\.\S+)\s+\d+\s+([0-9a-f]{8})\s+([0-9a-f]{8})", line)
    if m:
        cur = (m.group(1), int(m.group(2), 16), int(m.group(3), 16)); lib = None
        if m.group(1) in (".stack",): rows.append(("ram", "stack", cur[2], ".stack"))
        continue
    if cur and cur[0] == ".stack": continue
    m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(?:(?:(\S+)\s+)?:\s+)?(\S+?)\s+\((\S+)\)", line)   # a continuation row starts with ": member.obj", no library name
    if m and cur:
        addr, size = int(m.group(1), 16), int(m.group(2), 16)
        obj = m.group(4)
        if m.group(3): lib = m.group(3)
        region = "ram" if addr >= 0x20000000 else "flash"
        if cur[0] == ".stack": continue
        base = obj.replace(".obj", "").replace(".o", "")
        if base == "unity": owner = "unity"
        elif base in (suite, "runner"): owner = "suite"
        elif base in ("board", "ti_msp_dl_config", "startup_mspm0c110x_ticlang") or (lib or "").startswith("driverlib"): owner = "board"
        else: owner = "libs"
        rows.append((region, owner, size, cur[0]))
        continue
    m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+\((\S+)\)", line)   # linker-made pieces: cinit tables, holes
    if m and cur:
        region = "ram" if int(m.group(1), 16) >= 0x20000000 else "flash"
        rows.append((region, "libs", int(m.group(2), 16), cur[0]))
        continue
    m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+--HOLE--", line)
    if m and cur:
        rows.append(("flash", "libs", int(m.group(2), 16), cur[0]))
if "--static" in sys.argv:
    print(sum(s for r, o, s, n in rows if r == "ram" and o != "stack")); sys.exit()
tot = {}
for r, o, s, n in rows: tot.setdefault(o, {"flash": 0, "ram": 0})[r] += s
for o in ("unity", "suite", "board", "libs", "stack"):
    if o in tot: print(f"  {o:6} flash={tot[o]['flash']:5} ram={tot[o]['ram']:5}")
print(f"  total  flash={sum(v['flash'] for v in tot.values()):5} ram={sum(v['ram'] for v in tot.values()):5}")
