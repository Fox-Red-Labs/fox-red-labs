#!/usr/bin/env python3
"""Write the boot-configuration bytes of a built object or image as an Intel hex file.

  obj_to_hex.py <boot_config.o | image.out> <out.hex>

Keeps only the .BCRConfig bytes (at 0x80101800) and the .BSLConfig bytes (at 0x80101C00),
which are the bytes nonmain_check.py reads. Nothing else of the object is kept.
"""
import sys
sys.dont_write_bytecode = True
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nonmain_check as n


def rec(addr16, typ, data):
    b = bytes([len(data), addr16 >> 8, addr16 & 255, typ]) + data
    return ":" + b.hex().upper() + f"{(-sum(b)) & 255:02X}"


def main(src, dst):
    d = n.load(src)
    if d["bcr"] is None or d["bsl"] is None:
        raise SystemExit(f"{src}: no .BCRConfig and .BSLConfig sections")
    out = [rec(0, 4, bytes([0x80, 0x10]))]
    for base, data in ((n.BCR_ADDR, d["bcr"]), (n.BSL_ADDR, d["bsl"])):
        for i in range(0, len(data), 16):
            out.append(rec((base & 0xFFFF) + i, 0, data[i:i + 16]))
    out.append(rec(0, 1, b""))
    open(dst, "w").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
