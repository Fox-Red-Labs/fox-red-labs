#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Host test of host/make_uf2.py: round trip, header fields, padding, bad arguments. Run: python3 test/test_make_uf2.py"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "host"))
import make_uf2 as m

fails = checks = 0
def check(c, what):
    global fails, checks
    checks += 1
    if not c:
        fails += 1; print("  FAIL", what)

data = bytes((i * 31 + 7) & 0xFF for i in range(1000))
u = m.make_uf2(data, 0x4000, 0xA691D60D, 256)
check(len(u) == 4 * 512, "1000 bytes make 4 blocks of 512")
bl = list(m.parse_uf2(u))
check([b[0] for b in bl] == [0, 1, 2, 3] and all(b[1] == 4 for b in bl), "block numbers and numBlocks")
check([b[2] for b in bl] == [0x4000, 0x4100, 0x4200, 0x4300], "target addresses")
check(b"".join(b[3] for b in bl)[:1000] == data, "payload round trip")
check(b"".join(b[3] for b in bl)[1000:] == b"\xff" * 24, "last block padded with 0xFF")
check(all(b[4] == 0xA691D60D for b in bl), "family id")
import struct
check(struct.unpack_from("<I", u, 8)[0] == 0x2000, "family flag set, no other flag")
check(len(m.make_uf2(b"\x01" * 256, 0x4000)) == 512, "exactly one block")
for bad in ((b"x", 0x4004, 0xA691D60D, 256), (b"x", 0x4000, 0xA691D60D, 7), (b"x", 0x4000, 0xA691D60D, 480)):
    try: m.make_uf2(*bad); check(False, "bad argument accepted %r" % (bad[1:],))
    except ValueError: check(True, "bad argument refused")
try: list(m.parse_uf2(u[:-1])); check(False, "short file accepted")
except ValueError: check(True, "short file refused")
print("%d of %d checks passed" % (checks - fails, checks)); sys.exit(1 if fails else 0)
