#!/usr/bin/env python3
"""Make the files for the DFU bootloader from the objcopy binaries.

  mkdfu.py --boot boot.bin --app app.bin --version N --out-dir DIR [--corrupt-byte OFFSET] [--truncate BYTES]

Writes into DIR:
  app-vN.dfu       what `dfu-util -D` sends: the application, padded to 16 bytes, plus a 16-byte trailer
                   {'FRLI', payload length, CRC32 of the payload, version}
  full-vN.bin      a 128 kB flash image (0xFF fill): bootloader at 0, the application at 0x4000 and the image record
                   at 0x1FC00, for a probe write (the bootloader would have written the record itself after a download)
With --corrupt-byte the .dfu file gets one payload byte flipped after the CRC was computed (name suffix -corrupt);
with --truncate the .dfu file is cut to that many bytes (suffix -trunc). Both are for the refusal tests.
"""
import argparse, os, struct, sys, zlib

APP_BASE, REC_ADDR, FLASH = 0x4000, 0x1FC00, 0x20000

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--boot", required=True); ap.add_argument("--app", required=True)
    ap.add_argument("--version", type=int, required=True); ap.add_argument("--out-dir", required=True)
    ap.add_argument("--corrupt-byte", type=int); ap.add_argument("--truncate", type=int)
    ap.add_argument("--full-corrupt", type=int, help="also write full-vN-corrupt.bin: the flash image with one payload byte flipped under an intact record")
    a = ap.parse_args()
    boot = open(a.boot, "rb").read(); app = open(a.app, "rb").read()
    if len(boot) > APP_BASE: sys.exit("bootloader is %d bytes, over the 16 kB it may use" % len(boot))
    payload = app + b"\xff" * (-len(app) % 16)
    if len(payload) + 16 > REC_ADDR - APP_BASE: sys.exit("application too big")
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    trailer = struct.pack("<4sIII", b"FRLI", len(payload), crc, a.version)
    good = payload + trailer
    os.makedirs(a.out_dir, exist_ok=True)
    name = "app-v%d" % a.version
    f = bytearray(good)
    if a.corrupt_byte is not None:
        f[a.corrupt_byte] ^= 0x01; name += "-corrupt"
    if a.truncate is not None:
        f = f[:a.truncate]; name += "-trunc"
    open(os.path.join(a.out_dir, name + ".dfu"), "wb").write(bytes(f))
    if a.corrupt_byte is None and a.truncate is None:
        img = bytearray(b"\xff" * FLASH)
        img[0:len(boot)] = boot
        img[APP_BASE:APP_BASE + len(good)] = good
        img[REC_ADDR:REC_ADDR + 16] = struct.pack("<4sIII", b"FRLR", len(good), crc, a.version)
        open(os.path.join(a.out_dir, "full-v%d.bin" % a.version), "wb").write(bytes(img))
    if a.full_corrupt is not None and a.corrupt_byte is None and a.truncate is None:
        bad = bytearray(img); bad[APP_BASE + a.full_corrupt] ^= 0x01
        open(os.path.join(a.out_dir, "full-v%d-corrupt.bin" % a.version), "wb").write(bytes(bad))
    print("%s: %d bytes, payload %d, crc32 %08x" % (name + ".dfu", len(f), len(payload), crc))

main()
