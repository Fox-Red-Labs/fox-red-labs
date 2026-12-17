#!/usr/bin/env python3
"""Compare the dumped first-block outputs of a dsp image log with the float64 host reference. usage: check_dsp.py <log> ..."""
import sys, numpy as np, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logparse import parse, f32
R = np.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ref", "dsp_ref.npz"))
def check(path):
    T, OUT, _ = parse(path); res = {}
    for name, tok in OUT.items():
        y = f32(tok).astype(np.float64)
        if name.startswith("biq10_ch"):
            ch = int(name[8:]); ref = R["biq"][:ch].ravel()
        elif name.startswith("fir"): ref = R[name]
        elif name.startswith("rfft"):
            N = int(name[4:]); F = R["fft%d" % N]
            ref = np.empty(N); ref[0] = F[0].real; ref[1] = F[N // 2].real
            ref[2::2] = F[1:N // 2].real; ref[3::2] = F[1:N // 2].imag
        else: continue
        err = np.max(np.abs(y - ref)); scale = np.max(np.abs(ref)); rms = np.sqrt(np.mean((y - ref) ** 2)) / np.sqrt(np.mean(ref ** 2))
        res[name] = (err / scale, rms, len(y) == len(ref) and np.all(np.isfinite(y)))
    return res
if __name__ == "__main__":
    for p in sys.argv[1:]:
        print(p)
        for k, (e, r, ok) in check(p).items(): print("  %-12s max_err/max_ref=%.2e rms_err/rms_ref=%.2e finite=%s" % (k, e, r, ok))
