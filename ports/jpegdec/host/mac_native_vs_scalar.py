#!/usr/bin/env python3
"""Runs every configuration of the proof on both Mac builds and lists where the Apple-silicon default build (NEON, 64-bit bit buffer) differs from the build that takes the
board's path (scalar, 32-bit): the reference the board is compared with is the second one.   mac_native_vs_scalar.py <jd_host_native> <jd_host_board>"""
import os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from jpegdec_host import MATRIX, mac
nat, brd = sys.argv[1], sys.argv[2]; diff = 0
for (im, o, p) in MATRIX:
    a, b = mac(nat, im, o, p), mac(brd, im, o, p)
    same = all(a.get(k) == b.get(k) for k in ("pixels", "bytes", "calls", "w", "h", "rc", "err")); crc = a.get("crc") == b.get("crc")
    if not crc: diff += 1
    print("%-28s %s crc native=%s board-path=%s" % ("%s/o%d/p%d" % (im, o, p), "geometry same," if same else "GEOMETRY DIFFERS,", a["crc"], b["crc"]), "" if crc else "<- pixels differ")
print("%d of %d configurations differ in pixels between the NEON build and the board-path build" % (diff, len(MATRIX)))
