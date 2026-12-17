#!/usr/bin/env python3
"""make_rn_in.py <24-bit mono 48 kHz wav> <out src/rn_in.h>: 80 frames (480 samples each) of the noisy speech-like clip, from frame 1000, as 16-bit (top 16 bits of the 24-bit samples)."""
import sys, wave, numpy as np
w = wave.open(sys.argv[1]); b = np.frombuffer(w.readframes(w.getnframes()), dtype=np.uint8).reshape(-1, 3).astype(np.int32)
v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16); v = np.where(v >= 1 << 23, v - (1 << 24), v) >> 8
s = v.astype('<i2')[480 * 1000:480 * 1080]
open(sys.argv[2], 'w').write('#define RN_NF 80\nstatic const short rn_in[%d] = {\n' % len(s) + ',\n'.join(','.join(str(int(q)) for q in s[i:i + 24]) for i in range(0, len(s), 24)) + '\n};\n')
