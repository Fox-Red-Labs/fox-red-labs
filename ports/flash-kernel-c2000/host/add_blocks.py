#!/usr/bin/env python3
"""Append data blocks to an SCI8 boot table so an update reaches flash sectors the test applications do not use.
  add_blocks.py <in boot table .txt> <out .txt> <addr:words> [<addr:words> ...]     e.g. 0x8C000:3000
Block words follow a fixed pattern (word i of a block = (addr + i) * 40503 mod 65536, never 0xFFFF) so a read-back can tell a wrong word from an erased one."""
import re, sys
raw = bytes(int(x, 16) for x in re.findall(rb"[0-9A-Fa-f]{2}", open(sys.argv[1], "rb").read()))
assert raw[-2:] == b"\x00\x00"
body = bytearray(raw[:-2])
for spec in sys.argv[3:]:
    a, n = spec.split(":"); a = int(a, 0); n = int(n, 0)
    assert a % 8 == 0 and n % 8 == 0 and n < 65536
    body += bytes([n & 255, n >> 8, (a >> 16) & 255, (a >> 24) & 255, a & 255, (a >> 8) & 255])
    for i in range(n):
        w = ((a + i) * 40503) & 0xFFFF
        if w == 0xFFFF: w = 0xFFFE
        body += bytes([w & 255, w >> 8])
body += b"\x00\x00"
open(sys.argv[2], "w").write("".join(" ".join("%02X" % b for b in body[i:i + 16]) + " \n" for i in range(0, len(body), 16)))
print("wrote %s: %d bytes, blocks added %d" % (sys.argv[2], len(body), len(sys.argv) - 3))
