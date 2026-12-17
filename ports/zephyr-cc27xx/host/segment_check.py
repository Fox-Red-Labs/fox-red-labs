#!/usr/bin/env python3
"""List an ELF's loadable segments and compare its CCFG and SCFG with the ones read from the board.

  python3 segment_check.py <zephyr.elf> <backup folder with CCFG.bin and SCFG.bin>

Prints every PT_LOAD segment, whether main flash stays below the HSM area (0xE8000), and every byte range where the image's
CCFG (0x4E020000, 2 kB) or SCFG (0x4E040000, 1 kB) differs from the board's, with the field it falls in. Exit 0 when the
configuration is identical byte for byte, 1 when it differs (do not flash the image's own configuration), 2 when a segment
is outside main flash, CCFG or SCFG.
"""
import struct, sys
from pathlib import Path

elf, bk = sys.argv[1], Path(sys.argv[2])
d = Path(elf).read_bytes()
assert d[:4] == b"\x7fELF" and d[4] == 1
phoff, = struct.unpack_from("<I", d, 0x1C); phsz, phnum = struct.unpack_from("<HH", d, 0x2A)
segs = []
for i in range(phnum):
    t, off, va, pa, fs, ms, fl, al = struct.unpack_from("<8I", d, phoff + i * phsz)
    if t == 1 and fs:
        segs.append((pa, d[off:off + fs]))
bad = False
print("loadable segments (physical address, bytes):")
for pa, b in sorted(segs):
    where = "main flash" if pa < 0xE8000 else "CCFG" if pa == 0x4E020000 else "SCFG" if pa == 0x4E040000 else "OUTSIDE"
    if where == "OUTSIDE" or (where == "main flash" and pa + len(b) > 0xE8000):
        bad = True
    print(f"  0x{pa:08X}  {len(b):7d}  {where}")
main_end = max(pa + len(b) for pa, b in segs if pa < 0x4E000000)
print(f"main flash ends at 0x{main_end:X}; HSM area starts at 0xE8000: {'ok' if main_end <= 0xE8000 else 'REACHES THE HSM AREA'}")
cfg = {pa: b for pa, b in segs if pa >= 0x4E000000}
FIELDS = {0x4E020000: [(0x0, 0xC, "boot config"), (0xC, 0x10, "CRC32 of boot config"), (0x10, 0x74C, "CCFG body (permissions, debug authorization, flash protection)"),
                       (0x74C, 0x750, "CRC32 of body"), (0x750, 0x7D0, "user record"), (0x7D0, 0x7FC, "debug config"), (0x7FC, 0x800, "CRC32 of debug config")],
          0x4E040000: [(0x0, 0xE4, "SCFG body"), (0xE4, 0xE8, "CRC32 of body"), (0xE8, 0x400, "SCFG rest")]}
same = True
for base, name, size in ((0x4E020000, "CCFG", 2048), (0x4E040000, "SCFG", 1024)):
    board = (bk / f"{name}.bin").read_bytes()
    img = cfg.get(base)
    if img is None:
        print(f"{name}: the image has no {name} segment"); continue
    img = img[:size].ljust(size, b"\xff")
    diffs = [i for i in range(size) if img[i] != board[i]]
    print(f"{name}: image {len(cfg[base])} bytes, board {len(board)} bytes, differing bytes {len(diffs)}")
    if diffs:
        same = False
        runs, s = [], diffs[0]
        field = lambda i: next((n for a, b, n in FIELDS[base] if a <= i < b), "?")
        for a, b in zip(diffs, diffs[1:] + [None]):
            if b != a + 1 or (b is not None and field(b) != field(a)):
                runs.append((s, a)); s = b
        for lo, hi in runs:
            print(f"  0x{lo:03X} to 0x{hi:03X} ({hi - lo + 1} bytes)  {field(lo)}  image {img[lo:hi+1][:8].hex()}  board {board[lo:hi+1][:8].hex()}")
print("RESULT: configuration identical byte for byte" if same else "RESULT: configuration DIFFERS from the board's")
sys.exit(2 if bad else (0 if same else 1))
