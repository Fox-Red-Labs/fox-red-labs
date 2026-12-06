#!/usr/bin/env python3
"""Split a TI Arm Clang linker map into flash and RAM bytes per group: python3 map_sizes.py out/l1306/nanopb.map"""
import re, sys, collections
GROUPS = [("nanopb decoder (pb_decode, pb_common)", ("pb_decode.obj", "pb_common.obj")), ("nanopb encoder (pb_encode)", ("pb_encode.obj",)),
          ("generated tables (sensor.pb)", ("sensor.pb.obj",)), ("application (main)", ("main.obj",))]
flash, ram, used = collections.Counter(), collections.Counter(), {}
for line in open(sys.argv[1]):
    mu = re.match(r"\s+(FLASH|SRAM)\s+[0-9a-f]{8}\s+[0-9a-f]{8}\s+([0-9a-f]{8})", line)
    if mu: used[mu[1]] = int(mu[2], 16); continue
    mm = re.match(r"\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(\S+)\s+\((\S+)\)", line)
    if not mm: continue
    addr, size, obj, sec = int(mm[1], 16), int(mm[2], 16), mm[3], mm[4]
    g = next((n for n, objs in GROUPS if obj in objs), "other")
    if g == "other": continue
    if addr >= 0x20000000: ram[g] += size
    else: flash[g] += size
OTHER = "TI DriverLib, start-up, C library and padding"
flash[OTHER] = used["FLASH"] - sum(flash[n] for n, _ in GROUPS); ram[OTHER] = used["SRAM"] - sum(ram[n] for n, _ in GROUPS)
print("flash (bytes, code + constants):")
for n in [x[0] for x in GROUPS] + [OTHER]: print(f"  {flash[n]:6d}  {n}")
print(f"  {used["FLASH"]:6d}  total (the map's FLASH used)")
print("RAM (bytes: static data, and the stack the linker reserves):")
for n in [x[0] for x in GROUPS] + [OTHER]: print(f"  {ram[n]:6d}  " + (n if n != OTHER else "stack reservation and C library data"))
print(f"  {used["SRAM"]:6d}  total (the map's SRAM used)")
