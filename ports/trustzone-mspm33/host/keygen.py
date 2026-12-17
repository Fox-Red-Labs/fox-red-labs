#!/usr/bin/env python3
"""Make key.c (the 32-byte test key for the secure image) and expected.h (HMAC-SHA256 tags for the non-secure checks)
from a fixed phrase, or check that a non-secure image does not contain the key.  The key is a PUBLIC test value."""
import hashlib, hmac, os, sys

PHRASE = b"fox red labs trustzone test key, public, not a secret"
LENS = [0, 15, 64, 200, 1024]
KEY = hashlib.sha256(PHRASE).digest()

def msg(n):
    return bytes((i * 7 + 3) & 255 for i in range(n))

def tag(n):
    return hmac.new(KEY, msg(n), hashlib.sha256).digest()

def main():
    if sys.argv[1] == "--check-ns":
        out, img = sys.argv[2], sys.argv[3]
        data = open(os.path.join(out, img), "rb").read()
        if KEY in data or KEY[:8] in data:
            print("KEY FOUND IN NON-SECURE IMAGE"); sys.exit(1)
        print("key not in", img, "(%d bytes searched, full key and first 8 bytes)" % len(data)); return
    out = sys.argv[1]
    with open(os.path.join(out, "key.c"), "w") as f:
        f.write("#include <stdint.h>\nconst uint8_t tz_key_flash[32] __attribute__((used)) = {" + ",".join("0x%02x" % b for b in KEY) + "};\n")
    with open(os.path.join(out, "expected.h"), "w") as f:
        f.write("static const uint8_t expected_tag[5][32] = {\n" + ",\n".join("{" + ",".join("0x%02x" % b for b in tag(n)) + "}" for n in LENS) + "};\n")

if __name__ == "__main__":
    main()
