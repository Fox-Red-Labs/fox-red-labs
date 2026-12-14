#!/usr/bin/env python3
"""Independent reference for the CRC: table driven (the library's is bitwise), byte-wise over each 32-bit word most significant byte first.
CRC-32/MPEG-2: polynomial 0x04C11DB7, start 0xFFFFFFFF, no reflection, no final xor; check value for b"123456789" is 0x0376E6E7."""
import struct, sys
T = []
for i in range(256):
    c = i << 24
    for _ in range(8): c = ((c << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if c & 0x80000000 else (c << 1) & 0xFFFFFFFF
    T.append(c)
def crc(data, c=0xFFFFFFFF):
    for b in data: c = ((c << 8) & 0xFFFFFFFF) ^ T[(c >> 24) ^ b]
    return c
assert crc(b"123456789") == 0x0376E6E7
def words(ws): return crc(b"".join(struct.pack(">I", w) for w in ws))
if __name__ == "__main__":
    x = 12345; lcg = []
    for _ in range(256): x = (x * 1664525 + 1013904223) & 0xFFFFFFFF; lcg.append(x)       # the same generator is in test_stl_host.c
    vecs = {"zeros_16": [0] * 16, "ones_16": [0xFFFFFFFF] * 16, "ramp_64": list(range(64)), "lcg_256": lcg}
    for k, v in vecs.items(): print("%s %d 0x%08X" % (k, len(v), words(v)))
