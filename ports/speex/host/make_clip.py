#!/usr/bin/env python3
"""Cut the test clip: make_clip.py <16 kHz mono s16le raw of the full recording> <out.raw> [seconds]
Takes the window of the recording with the most voiced 20 ms frames, normalises its peak to 0.5 of full scale.
Source and licence: see README.md ("Test clip")."""
import sys, numpy as np
src, out = sys.argv[1], sys.argv[2]
sec = float(sys.argv[3]) if len(sys.argv) > 3 else 4.0
x = np.memmap(src, dtype="<i2", mode="r")
fr = 320
nfr = len(x) // fr
X = np.asarray(x[:nfr * fr], dtype=np.float64).reshape(nfr, fr)
X = X - X.mean(axis=1, keepdims=True)
rms = np.sqrt(np.mean(X ** 2, axis=1))
# voiced frame: a normalised autocorrelation peak above 0.5 at a pitch lag of 60 to 400 Hz (applause and noise have none)
F = np.fft.rfft(X, 2 * fr, axis=1)
ac = np.fft.irfft(np.abs(F) ** 2, axis=1)[:, :fr]
lo, hi = 16000 // 400, 16000 // 60
voiced = (ac[:, 0] > 0) & (ac[:, lo:hi].max(axis=1) / np.maximum(ac[:, 0], 1) > 0.5) & (rms > 300)
w = int(sec * 50)
cs = np.concatenate([[0], np.cumsum(voiced.astype(np.float64))])
score = cs[w:] - cs[:-w]
best = int(np.argmax(score))
seg = np.asarray(x[best * fr:(best + w) * fr], dtype=np.float64)
seg = seg * (0.5 * 32767 / np.max(np.abs(seg)))
np.round(seg).astype("<i2").tofile(out)
print("window start %.2f s, %d of %d frames voiced, rms %.0f" % (best * 0.02, score[best], w, np.sqrt(np.mean(seg ** 2))))
