#!/usr/bin/env python3
"""Sums the input sections of a TI linker map by group: ChibiOS RT kernel (ch*.o, osal), HAL core and port, ChibiOS test suite, this port's board
files, TI SDK libraries (DriverLib, start-up, arch), libc and others. Splits flash (.text, .rodata, .cinit, .intvecs) from RAM (.data, .bss, .stack, .sysmem).
  python3 host/sizes.py out/rt/chibios.map > logs/size-by-part.txt"""
import re, sys, collections
FLASH = {".text", ".rodata", ".cinit", ".intvecs", ".binit"}
grp = collections.OrderedDict()
cur = None
for l in open(sys.argv[1]):
    m = re.match(r"^(\.\S+)\s+\d+\s+([0-9a-f]{8})\s+([0-9a-f]{8})", l)
    if m:
        cur = m.group(1); continue
    m = re.match(r"^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(?:(\S+\.a) : )?(\S+?)(?:\.obj|\.o)? \(", l)
    if m and cur:
        size = int(m.group(2), 16); lib = m.group(3); obj = m.group(4)
        if lib: g = "TI SDK lib " + re.sub(r"_ti_sdk.*|_m33.*|^lib", "", lib) if "rts" not in lib and "libc" not in lib else "libc"
        elif obj.startswith("rt_test") or obj.startswith("ch_test"): g = "ChibiOS test suite"
        elif obj.startswith(("main_", "board", "ti_sdk_dl_config")): g = "this port: main, board, SysConfig code"
        elif obj.startswith(("hal_lld", "hal_pal_lld", "hal_serial_lld")): g = "this port: HAL LLD (TI/AM13)"
        elif obj.startswith(("hal", "osal", "nvic", "chprintf")): g = "ChibiOS HAL core, OSAL, nvic, chprintf"
        elif obj.startswith(("ch", "oop")): g = "ChibiOS RT kernel, oslib, port (chcore)"
        else: g = "other: " + obj
        k = "flash" if cur in FLASH else "ram"
        grp.setdefault(g, {"flash": 0, "ram": 0})[k] += size
tot = {"flash": 0, "ram": 0}
for g, v in grp.items():
    print("%-48s flash %7d  ram %7d" % (g, v["flash"], v["ram"])); tot["flash"] += v["flash"]; tot["ram"] += v["ram"]
print("%-48s flash %7d  ram %7d" % ("TOTAL (sum of input sections)", tot["flash"], tot["ram"]))
