#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Turn a raw .bin into a .uf2 file, or check a .uf2 file. Written from the UF2 format description
(https://github.com/microsoft/uf2).

  make_uf2.py app.bin -o app.uf2 [--base 0x4000] [--family 0xA691D60D] [--block 256]
  make_uf2.py --info app.uf2

Each block is 512 bytes: 32-byte header, up to 476 bytes of payload (256 by default), end magic. The family id goes
in the file-size field with flag 0x2000 set. The default base is the application base of the LP-MSPM0G5187 bootloader.
The family id is provisional: chosen at random for this lab, not registered with the UF2 family list.
"""
import argparse, struct, sys

MAGIC0, MAGIC1, MAGIC_END = 0x0A324655, 0x9E5D5157, 0x0AB16F30
FLAG_FAMILY = 0x2000
DEFAULT_FAMILY = 0xA691D60D
DEFAULT_BASE = 0x4000


def make_uf2(data: bytes, base: int = DEFAULT_BASE, family: int = DEFAULT_FAMILY, block: int = 256) -> bytes:
    if not 8 <= block <= 476 or block % 8:
        raise ValueError("block size must be a multiple of 8 between 8 and 476")
    if base % 8:
        raise ValueError("base address must be a multiple of 8")
    pad = (-len(data)) % block
    data = data + b"\xff" * pad            # the last block is filled with erased-flash bytes
    n = len(data) // block
    out = bytearray()
    for i in range(n):
        payload = data[i * block:(i + 1) * block]
        hdr = struct.pack("<8I", MAGIC0, MAGIC1, FLAG_FAMILY, base + i * block, block, i, n, family)
        out += hdr + payload + b"\x00" * (476 - block) + struct.pack("<I", MAGIC_END)
    return bytes(out)


def parse_uf2(buf: bytes):
    """Yield (block_no, num_blocks, addr, payload, family) for every block; raise ValueError on a bad block."""
    if len(buf) % 512:
        raise ValueError("file size is not a multiple of 512")
    for off in range(0, len(buf), 512):
        m0, m1, flags, addr, size, no, num, fam = struct.unpack_from("<8I", buf, off)
        end, = struct.unpack_from("<I", buf, off + 508)
        if (m0, m1, end) != (MAGIC0, MAGIC1, MAGIC_END):
            raise ValueError("bad magic in block at offset %d" % off)
        yield no, num, addr, buf[off + 32:off + 32 + size], fam


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input")
    ap.add_argument("-o", "--output")
    ap.add_argument("--base", type=lambda s: int(s, 0), default=DEFAULT_BASE)
    ap.add_argument("--family", type=lambda s: int(s, 0), default=DEFAULT_FAMILY)
    ap.add_argument("--block", type=int, default=256)
    ap.add_argument("--info", action="store_true", help="describe a .uf2 file instead of making one")
    a = ap.parse_args()
    if a.info:
        blocks = list(parse_uf2(open(a.input, "rb").read()))
        lo = min(b[2] for b in blocks); hi = max(b[2] + len(b[3]) for b in blocks)
        print("%d blocks, addresses 0x%08X to 0x%08X, family 0x%08X, numBlocks field %d"
              % (len(blocks), lo, hi - 1, blocks[0][4], blocks[0][1]))
        return 0
    if not a.output:
        ap.error("-o is required")
    data = open(a.input, "rb").read()
    uf2 = make_uf2(data, a.base, a.family, a.block)
    open(a.output, "wb").write(uf2)
    print("%s: %d bytes of image at 0x%08X -> %d blocks, %d bytes, family 0x%08X" % (a.output, len(data), a.base, len(uf2) // 512, len(uf2), a.family))
    return 0


if __name__ == "__main__":
    sys.exit(main())
