#!/usr/bin/env python3
"""Sign an application image for the signed bootloader (build.sh with SIGNED=1). Python standard library only. SPDX-License-Identifier: BSD-3-Clause
  python3 host/sign_image.py <key file> <app_A.bin or app_B.bin> <version> <output>      uses up one signature of the key
The output is the image padded to 8 bytes, then the signature. Send it with uu.py and the same --version: the version is part of what is signed."""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "portability", "lms-verify", "host"))
import lms_sign
SLOT_IMG = (0x03800, 0x11C00); MAGIC = 0x47495355


def base_of(image):
    reset = struct.unpack("<I", image[4:8])[0]    # the reset vector tells which slot the image is linked for
    return SLOT_IMG[1] if reset >= SLOT_IMG[1] else SLOT_IMG[0]


def message(image, version, base=None):
    image += b"\xff" * (-len(image) % 8)
    return struct.pack("<4I", MAGIC, version, base_of(image) if base is None else base, len(image)) + image


def sign(key, image, version):
    m = message(image, version); s, q, left = lms_sign.sign(key, m)
    print(f"signed version {version} with leaf {q}, {left} signatures left", file=sys.stderr)
    return m[16:] + s


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    open(sys.argv[4], "wb").write(sign(sys.argv[1], open(sys.argv[2], "rb").read(), int(sys.argv[3])))
