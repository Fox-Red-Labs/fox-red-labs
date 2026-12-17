#!/usr/bin/env python3 -I
"""mkhex.py <in.bin> <base address> <out.hex>: Intel HEX of one binary at a base address (16-byte data records)."""
import sys

data = open(sys.argv[1], 'rb').read()
base = int(sys.argv[2], 0)


def rec(addr16, typ, payload):
    b = bytes([len(payload), addr16 >> 8, addr16 & 255, typ]) + bytes(payload)
    return ':' + (b + bytes([(-sum(b)) & 255])).hex().upper()


lines = []
for off in range(0, len(data), 16):
    a = base + off
    if off == 0 or (a & 0xFFFF) < 16:
        lines.append(rec(0, 4, [(a >> 24) & 255, (a >> 16) & 255]))
    lines.append(rec(a & 0xFFFF, 0, data[off:off + 16]))
lines.append(rec(0, 1, []))
open(sys.argv[3], 'w').write('\n'.join(lines) + '\n')
