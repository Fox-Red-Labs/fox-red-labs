#!/usr/bin/env python3
"""Make the .hex that is flashed: main flash from the image, the board's own CCFG and SCFG from the backup.

  python3 make_hex.py <zephyr.elf> <backup folder with CCFG.bin and SCFG.bin> <out.hex>

A DSLite load erases main flash, CCFG and SCFG first, so the hex must carry a CCFG and SCFG. This one carries the bytes the
board held before (the backup), never the image's own. It refuses main flash that reaches the HSM area (0xE8000).
"""
import struct, sys
from pathlib import Path

elf, bk, out = sys.argv[1], Path(sys.argv[2]), sys.argv[3]
d = Path(elf).read_bytes()
phoff, = struct.unpack_from("<I", d, 0x1C); phsz, phnum = struct.unpack_from("<HH", d, 0x2A)
main = []
for i in range(phnum):
    t, off, va, pa, fs, ms, fl, al = struct.unpack_from("<8I", d, phoff + i * phsz)
    if t == 1 and fs and pa < 0x4E000000:
        main.append((pa, d[off:off + fs]))
main.sort()
end = max(pa + len(b) for pa, b in main)
assert end <= 0xE8000, "main flash reaches the HSM area"
ccfg, scfg = (bk / "CCFG.bin").read_bytes(), (bk / "SCFG.bin").read_bytes()
assert len(ccfg) == 2048 and len(scfg) == 1024

def ihex(chunks):
    def rec(a16, typ, data):
        b = bytes([len(data), a16 >> 8, a16 & 0xFF, typ]) + data
        return ":" + (b + bytes([(-sum(b)) & 0xFF])).hex().upper()
    lines, upper = [], None
    for base, data in chunks:
        for o in range(0, len(data), 16):
            a = base + o
            if a >> 16 != upper:
                upper = a >> 16; lines.append(rec(0, 4, upper.to_bytes(2, "big")))
            lines.append(rec(a & 0xFFFF, 0, data[o:o + 16]))
    return "\n".join(lines + [":00000001FF"]) + "\n"

Path(out).write_text(ihex(main + [(0x4E020000, ccfg), (0x4E040000, scfg)]))
print(f"main flash 0x{main[0][0]:X} to 0x{end:X} ({sum(len(b) for _, b in main)} bytes) from the image; CCFG and SCFG from the backup")
