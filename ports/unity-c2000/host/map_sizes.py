#!/usr/bin/env python3
"""Sizes from a cl2000 linker map: map_sizes.py <map> <name>. Prints one line: flash and RAM words and bytes, plus the sections.
A C28x word is 16 bits, so bytes are twice the words."""
import re, sys
m = open(sys.argv[1]).read()
areas = {}
for r in re.finditer(r"^\s+(FLASH_MAIN|FLASH_LOW|BEGIN|RAMLS01|RAMM0|RAMM1)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", m, re.M):
    areas[r.group(1)] = (int(r.group(3), 16), int(r.group(4), 16))
fl = sum(areas.get(k, (0, 0))[1] for k in ("FLASH_MAIN", "FLASH_LOW", "BEGIN"))
ram = sum(areas.get(k, (0, 0))[1] for k in ("RAMLS01", "RAMM0", "RAMM1"))
secs = {}
for r in re.finditer(r"^(\.text|\.const|\.cinit|\.bss|\.data|\.stack|\.switch|\.init_array|\.TI\.ramfunc|codestart)\s+(?:\w+\s+)?[0-9a-f]{8}\s+([0-9a-f]{8})", m, re.M):
    secs[r.group(1)] = secs.get(r.group(1), 0) + int(r.group(2), 16)
print("%s flash_words=%d flash_bytes=%d ram_words=%d ram_bytes=%d sections_words: %s" % (
    sys.argv[2], fl, fl * 2, ram, ram * 2, " ".join("%s=%d" % kv for kv in sorted(secs.items()))))
