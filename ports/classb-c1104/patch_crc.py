#!/usr/bin/env python3
"""Pad a flash image to 16 kB with 0xFF and write its CRC-16 into the last two bytes.
CRC-16 as the C1104's hardware block computes it: poly 0x1021, seed 0xFFFF, bytes in flash order, most significant bit first
(checked against TI's example: words 5812 3B4A FECA 0C74 842F 0000 give 5B56).   patch_crc.py in.bin out.bin"""
import sys
def crc16(data, c=0xFFFF):
    for x in data:
        for b in range(7, -1, -1):
            top = (c >> 15) & 1; c = (c << 1) & 0xFFFF
            if top ^ ((x >> b) & 1): c ^= 0x1021
    return c
if __name__ == "__main__":
    ex = b"".join(w.to_bytes(2, "little") for w in (0x5812, 0x3B4A, 0xFECA, 0x0C74, 0x842F, 0x0000))
    assert crc16(ex) == 0x5B56, "reference vector"
    d = bytearray(open(sys.argv[1], "rb").read()); assert len(d) <= 0x3FFE
    d += b"\xff" * (0x4000 - len(d)); c = crc16(d[:0x3FFE]); d[0x3FFE:] = c.to_bytes(2, "little")
    open(sys.argv[2], "wb").write(d); print(f"crc16 {c:04X} over 16382 bytes, image padded to 16384")
