#!/usr/bin/env python3
"""Print the CC23x0 CCFG fields that decide whether an image can lock the chip,
and check the four CCFG checksums against an independent CRC32.
   python3 check_ccfg.py out/*.hex      (needs the intelhex package)
Layout from TI's hw_ccfg.h (cc23x0r5). Permission nibble 0xA = allow."""
import binascii, struct, sys
from intelhex import IntelHex

BASE = 0x4E020000
PERMS = ["allowReturnToFactory", "allowFakeStby", "allowToolsClientMode", "allowChipErase",
         "allowFlashProgram", "allowFlashVerify", "allowEnergyTrace", "allowDebugPort"]
CRCS = [("bootCfg", 0x000, 0x00B, 0x00C), ("main CCFG", 0x010, 0x74B, 0x74C),
        ("user record", 0x750, 0x7CB, 0x7CC), ("debug config", 0x7D0, 0x7FB, 0x7FC)]

for f in sys.argv[1:]:
    h = IntelHex(f)
    w = lambda off: struct.unpack("<I", bytes(h[BASE + off + i] for i in range(4)))[0]
    print(f)
    print("  segments:", ", ".join(f"0x{a:08X}-0x{b - 1:08X}" for a, b in h.segments()))
    p = w(0x18)
    print(f"  permissions word 0x4E020018 = 0x{p:08X}")
    for i, n in enumerate(PERMS):
        v = (p >> (4 * i)) & 0xF
        print(f"    {n:22s} 0x{v:X} {'allow' if v == 0xA else 'NOT ALLOW'}")
    print(f"  misc byte 0x4E02001C = 0x{h[BASE + 0x1C]:02X}")
    print(f"  write/erase protect: main 0-31 0x{w(0x20):08X}, main 32-255 0x{w(0x24):08X}, aux 0x{w(0x28):08X} (1 = not protected for main sectors)")
    print(f"  debug authorization 0x4E0207D0 = 0x{h[BASE + 0x7D0]:02X}")
    for name, a, b, at in CRCS:
        calc = binascii.crc32(bytes(h[BASE + i] for i in range(a, b + 1))) & 0xFFFFFFFF
        have = w(at)
        print(f"  CRC {name:12s} in image 0x{have:08X}, computed 0x{calc:08X} {'match' if have == calc else 'MISMATCH'}")
