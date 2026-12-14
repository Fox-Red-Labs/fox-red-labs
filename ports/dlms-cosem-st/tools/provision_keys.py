#!/usr/bin/env python3
"""Write the meter's key record (layout in src/meter_port.h). Three targets:
  --image FILE [--offset 0x1000]   a host flash image (the native meter's, 4 pages of log then the key page)
  --bin FILE                       the 64 raw bytes
  --hex FILE [--base 0x1EC00]      Intel HEX of the record at the board address; with --merge IMAGE.hex the record is added to that image
                                   (convert a build first: tiarmobjcopy -O ihex dlms_<board>.out dlms.hex), then flash the merged file
                                   with: python3 tools/frl/frl.py flash --board B --image merged.hex --probe S
Keys: --block and --auth are 32 hex digits; --secret is the low-level password, 1 to 16 characters (or --secret-hex).
--random makes fresh random keys and prints them once: store them in your key system, they are not kept here."""
import argparse, os, secrets, struct, sys

def crc16(b):
    c = 0xFFFF
    for x in b:
        c ^= x << 8
        for _ in range(8): c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c

def record(block, auth, secret):
    assert len(block) == 16 and len(auth) == 16 and 1 <= len(secret) <= 16
    r = b"MKEY" + struct.pack("<I", 1) + block + auth + struct.pack("<I", len(secret)) + secret.ljust(16, b"\0")
    return r + struct.pack("<I", crc16(r))

def ihex(data, base):
    out = []; ext = (base >> 16) & 0xFFFF
    def rec(addr, t, d): 
        b = bytes([len(d), addr >> 8, addr & 255, t]) + d; return ":" + (b + bytes([(-sum(b)) & 255])).hex().upper()
    out.append(rec(0, 4, struct.pack(">H", ext)))
    for i in range(0, len(data), 16): out.append(rec((base + i) & 0xFFFF, 0, data[i:i + 16]))
    return out

def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--block"); a.add_argument("--auth"); a.add_argument("--secret"); a.add_argument("--secret-hex"); a.add_argument("--random", action="store_true")
    a.add_argument("--image"); a.add_argument("--offset", default="0x1000"); a.add_argument("--bin"); a.add_argument("--hex"); a.add_argument("--base", default="0x1EC00"); a.add_argument("--merge")
    o = a.parse_args()
    if o.random: block, auth, secret = secrets.token_bytes(16), secrets.token_bytes(16), secrets.token_hex(8).encode()
    else:
        if not (o.block and o.auth and (o.secret or o.secret_hex)): a.error("give --block, --auth and --secret, or --random")
        block, auth = bytes.fromhex(o.block), bytes.fromhex(o.auth); secret = bytes.fromhex(o.secret_hex) if o.secret_hex else o.secret.encode()
    rec = record(block, auth, secret)
    if o.random: print("block key %s\nauthentication key %s\nlow-level secret %s" % (block.hex(), auth.hex(), secret.decode()))
    if o.image:
        off = int(o.offset, 0); d = bytearray(open(o.image, "rb").read()); d += b"\xff" * max(0, off + 64 - len(d))
        if d[off:off + 64] != b"\xff" * 64: sys.exit("the key page is not blank: erase it first (flash cannot be rewritten)")
        d[off:off + 64] = rec; open(o.image, "wb").write(d)
    if o.bin: open(o.bin, "wb").write(rec)
    if o.hex:
        lines = ihex(rec, int(o.base, 0)); body = []
        if o.merge: body = [l for l in open(o.merge).read().split() if not l.startswith(":00000001")]
        open(o.hex, "w").write("\n".join(body + lines + [":00000001FF"]) + "\n")
    if not (o.image or o.bin or o.hex): a.error("give --image, --bin or --hex")

if __name__ == "__main__": main()
