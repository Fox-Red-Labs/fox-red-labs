#!/usr/bin/env python3
"""Time one update in pieces and read the bootloader's own flash timers before the end frame resets it.

  python3 host/measure.py --serial <probe serial> --images out [--image v2]

Prints: bytes, total seconds on the Mac clock, seconds in the start frame (header sector erase), seconds in the data blocks, seconds in the end frame
(image check, header write), and from the bootloader's hello answer the time it spent inside the SDK flash driver (microseconds for the sector
erases and for the 16-byte programs, with their counts). The difference between the data-block time and the driver time is the link and the CRC work.
"""
import argparse, os, struct, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uu


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True); ap.add_argument("--images", default="out"); ap.add_argument("--image", default="v2")
    a = ap.parse_args()
    L = uu.Link(a.serial)
    L.s.write(b"U"); time.sleep(0.4)
    h = L.hello(timeout=3.0)
    img = open("%s/app_%s_%s.bin" % (a.images, a.image, "AB"[h["target_slot"]]), "rb").read()
    crc = uu.crc32(img)
    t0 = time.time()
    r = L.request("S", struct.pack("<III", h["running_version"] + 1, len(img), crc), timeout=3.0)
    t1 = time.time()
    nxt = 0
    while nxt < len(img):
        r = L.request("D", struct.pack("<I", nxt) + img[nxt:nxt + uu.BLOCK], timeout=1.0)
        nxt = struct.unpack("<II", r[1][:8])[1]
    t2 = time.time()
    hh = uu.parse_hello(L.request("H")[1])
    t3 = time.time()
    r = L.request("E", timeout=5.0)
    t4 = time.time()
    blocks = (len(img) + uu.BLOCK - 1) // uu.BLOCK
    print("bytes=%d blocks=%d total_s=%.3f start_frame_s=%.3f data_s=%.3f end_frame_s=%.3f" % (len(img), blocks, t4 - t0 - (t3 - t2), t1 - t0, t2 - t1, t4 - t3))
    print("flash_driver: erase_us=%d erase_sectors=%d (%.0f us each) program_us=%d program_16B_chunks=%d (%.0f us each)" % (
        hh["erase_us"], hh["erase_n"], hh["erase_us"] / max(1, hh["erase_n"]), hh["prog_us"], hh["prog_chunks"], hh["prog_us"] / max(1, hh["prog_chunks"])))
    print("data_s_minus_driver_s=%.3f" % ((t2 - t1) - (hh["erase_us"] + hh["prog_us"]) / 1e6 + 0.0))
    uu.watch(L, 3.0)


if __name__ == "__main__":
    main()
