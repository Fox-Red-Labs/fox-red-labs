#!/usr/bin/env python3
"""check_rn.py <board log> <host output s16 file, 80 frames>: SNR of the board's last 40 frames against the host build's, same sources and input."""
import sys, numpy as np
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from logparse import parse, s16
T, OUT, other = parse(sys.argv[1])
b = s16(OUT["rnnoise_out_last40"]).astype(np.float64)
h = np.fromfile(sys.argv[2], dtype="<i2")[40 * 480:].astype(np.float64)
n = np.sum((b - h) ** 2); snr = 10 * np.log10(np.sum(h ** 2) / n) if n > 0 else float("inf")
print("board vs host, last 40 frames: SNR %.1f dB, max abs diff %d, identical samples %d of %d" % (snr, np.abs(b - h).max(), int(np.sum(b == h)), len(b)))
