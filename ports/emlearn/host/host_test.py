#!/usr/bin/env python3
"""Builds board/main.c on this computer with board/host/board.h, sends it all the test vectors and compares each class with scikit-learn's.
  python3 host/host_test.py        ends 'EMLEARN HOST TEST: PASS'. Needs numpy. Control: a build with -DNO_MLP must agree on the forest and not on the MLP."""
import os, struct, subprocess, sys, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); PORT = os.path.dirname(HERE)
EML = os.path.join(PORT, "..", "..", "third-party", "emlearn", "emlearn")
t = np.load(os.path.join(HERE, "testset.npz"))


def run(d, name, flags):
    exe = os.path.join(d, name)
    subprocess.run(["cc", "-O2", "-w", "-I", os.path.join(PORT, "board", "host"), "-I", os.path.join(PORT, "gen"), "-I", EML] + flags +
                   [os.path.join(PORT, "board", "main.c"), "-lm", "-o", exe], check=True)
    req = b"P" + b"".join(tag + x.tobytes() for tag in (b"R", b"M") for x in t["X"])
    out = subprocess.run([exe], input=req, capture_output=True, check=True, timeout=60).stdout
    n = len(t["X"])
    assert len(out) == 5 * (1 + 2 * n) and out[0:1] == b"K" and struct.unpack("<I", out[1:5])[0] == 1000000, "bad replies"
    cls = np.frombuffer(out[5:], np.uint8)[::5]
    return int((cls[:n] == t["pred_rf"]).sum()), int((cls[n:] == t["pred_mlp"]).sum()), n


with tempfile.TemporaryDirectory() as d:
    rf, mlp, n = run(d, "both", []); crf, cmlp, _ = run(d, "no_mlp", ["-DNO_MLP"])
print("forest %d/%d, MLP %d/%d agree with scikit-learn; control without the MLP: forest %d, MLP %d" % (rf, n, mlp, n, crf, cmlp))
ok = rf == n and mlp == n and crf == n and cmlp < n // 2
print("EMLEARN HOST TEST: " + ("PASS" if ok else "FAIL"))
sys.exit(0 if ok else 1)
