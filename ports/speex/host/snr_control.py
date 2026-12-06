#!/usr/bin/env python3
"""Mac-only controls for the segmental SNR column: snr_control.py <ref_fixed binary> <scratch dir>
For the narrowband clip at four qualities (complexity 3): the SNR of the decoded audio; the same with the decoder's enhancer off (second reference build,
-DSPXR_ENH=0, made here); and the control that shows the number means something: the same decoded audio shifted by one 20 ms frame (SNR falls to about 0 dB or below)."""
import subprocess, sys, pathlib, importlib.util
import numpy as np
HERE = pathlib.Path(__file__).resolve().parent
src = (HERE / "speex_host.py").read_text().split("def main")[0]
ns = {"__file__": str(HERE / "speex_host.py")}; exec(compile(src, "speex_host_head", "exec"), ns)
seg_snr = ns["seg_snr"]
ref, S = sys.argv[1], pathlib.Path(sys.argv[2])
ref0 = S / "ref_enh0"
txt = (HERE / "build_ref.sh").read_text().replace("-DEXPORT=", "-DEXPORT= -DSPXR_ENH=0").replace('HERE="$(cd "$(dirname "$0")" && pwd)"', 'HERE="%s"' % HERE)
(S / "build_ref0.sh").write_text(txt)
subprocess.run(["bash", str(S / "build_ref0.sh"), str(ref0), "fixed"], check=True)
x = np.fromfile(S / "clip8k.raw", "<i2")
print("| Quality | Segmental SNR (dB) | Enhancer off | Decoded audio shifted one frame |\n|---|---|---|---|")
for q in (2, 5, 8, 10):
    r = []
    for b in (ref, ref0):
        subprocess.run([str(b), "0", str(q), "3", "0", str(S / "clip8k.raw"), str(S / "c.pkt"), str(S / "c.pcm")], capture_output=True, check=True)
        y = np.fromfile(S / "c.pcm", "<i2"); r.append(seg_snr(x, y, 160)[0])
    ys = np.concatenate([np.zeros(160, "<i2"), y])
    # shifted copy, re-aligned by the same delay search: fixed delay 79 + 160 samples would be found, so score it at the unshifted delay instead
    n = min(len(x), len(y) - 79 - 160)
    xs = x[:n].astype(float); es = y[79 + 160:79 + 160 + n].astype(float)
    nn = n // 160 * 160; X = xs[:nn].reshape(-1, 160); E = es[:nn].reshape(-1, 160)
    s = (X ** 2).sum(1); e = ((X - E) ** 2).sum(1); k = s > 1e-4 * 32768.0 ** 2 * 160 / 100
    sh = float(np.mean(np.clip(10 * np.log10(s[k] / np.maximum(e[k], 1e-9)), -10, 35)))
    print("| %d | %.1f | %.1f | %.1f |" % (q, r[0], r[1], sh))
