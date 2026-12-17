#!/usr/bin/env python3
"""Flash and RAM of ThreadX images from their linker maps: python3 host/sizes.py out/<image>/threadx.map ... > logs/size.txt
Splits the MODULE SUMMARY into ThreadX kernel and port (libtx.a), the program (main.obj or min.obj), TI start-up, SysConfig and DriverLib, and the C runtime.
Flash = code + read-only data; RAM = read-write data (zero-filled included). The RAM column includes the interrupt stack; the linker's own used totals are printed under each table. Sizes are the linker's, in bytes."""
import re, sys
for path in sys.argv[1:]:
    txt = open(path).read()
    fl = int(re.search(r"^\s+FLASH\s+\w+\s+\w+\s+(\w+)", txt, re.M).group(1), 16); ram = int(re.search(r"^\s+SRAM\s+\w+\s+\w+\s+(\w+)", txt, re.M).group(1), 16)
    summ = txt.split("MODULE SUMMARY")[1].split("LINKER GENERATED")[0]
    g = {}; lib = ""
    for ln in summ.splitlines():
        s = ln.strip()
        if s.endswith(("/", ".a")) or s == "<current directory>": lib = s; continue
        m = re.match(r"^(\S+?):?\s+(\d+)\s+(\d+)\s+(\d+)\s*$", s)
        if not m or s.startswith(("Total", "Grand")): continue
        n, c, r, w = m.group(1), int(m.group(2)), int(m.group(3)), int(m.group(4))
        if lib.endswith("libtx.a"): k = "ThreadX kernel and port"
        elif n in ("main.obj", "min.obj"): k = "the program (this folder's main or min)"
        elif "driverlib" in lib or n.startswith(("startup", "ti_msp")): k = "TI start-up, SysConfig output, DriverLib"
        else: k = "C runtime and compiler helpers"
        a = g.setdefault(k, [0, 0, 0]); a[0] += c; a[1] += r; a[2] += w
    print(f"== {path}")
    print(f"{'part':<44}{'code':>8}{'rodata':>8}{'RAM':>8}")
    tc = tr = tw = 0
    for k, (c, r, w) in sorted(g.items()):
        print(f"{k:<44}{c:>8}{r:>8}{w:>8}"); tc += c; tr += r; tw += w
    print(f"{'total':<44}{tc:>8}{tr:>8}{tw:>8}   (module sum)\nlinker: flash used {fl} bytes, RAM used {ram} bytes (RAM includes the interrupt stack)\n")
