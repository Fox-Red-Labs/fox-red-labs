#!/usr/bin/env python3
"""run_eval.py --port P --model <kws|ic|vww|ad> --tflite F --data D.npz --n N --out DIR [--seed S] [--tag T]
Sends N test inputs (a seeded random subset, the same for the same --seed) to the board, one inference each, and compares every
output tensor with the same .tflite run in the LiteRT interpreter on the Mac (reference CPU kernels, no delegate).
Prints one RESULT line: bit-exact matches, board and Mac accuracy (classification), cycles median/worst/min, microseconds at 200 MHz.
D.npz holds x (int8, N x input bytes) and y (labels). For anomaly detection use run_ad.py."""
import argparse, json, os, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dev import Dev
from ai_edge_litert.interpreter import Interpreter, OpResolverType
ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True); ap.add_argument("--model", required=True); ap.add_argument("--tflite", required=True)
ap.add_argument("--data", required=True); ap.add_argument("--n", type=int, default=200); ap.add_argument("--seed", type=int, default=1)
ap.add_argument("--host-tflm", required=True, help="binary from build_host_tflm.sh"); ap.add_argument("--out", required=True); ap.add_argument("--tag", default=""); ap.add_argument("--baud", type=int, default=2000000)
a = ap.parse_args()
D = np.load(a.data); X, Y = D["x"], D["y"]
# The TFLite Micro build on the Mac is the first comparison. Three LiteRT CPU kernel sets on the Mac: BUILTIN_REF (reference kernels), BUILTIN_WITHOUT_DEFAULT_DELEGATES (its optimised kernels,
# no XNNPACK) and AUTO (what the default interpreter does: optimised kernels plus the XNNPACK delegate). They differ from each other in rounding
# on some inputs, so the board is compared with all three; "bit_exact" below is against BUILTIN_REF.
MODES = ["BUILTIN_REF", "BUILTIN_WITHOUT_DEFAULT_DELEGATES", "AUTO"]
its = []
for m in MODES:
    t = Interpreter(a.tflite, experimental_op_resolver_type=getattr(OpResolverType, m)); t.allocate_tensors(); its.append(t)
ii, oi = its[0].get_input_details()[0], its[0].get_output_details()[0]
def mac(x, k=0):
    t = its[k]; t.set_tensor(ii["index"], x.reshape(ii["shape"])); t.invoke(); return t.get_tensor(oi["index"]).reshape(-1).copy()
# Mac accuracy over the whole set (for context) and over the subset
dev = Dev(a.port, a.baud); info = dev.info()
assert info["ready"] and info["in_bytes"] == X.shape[1], info
idx = np.random.RandomState(a.seed).permutation(len(X))[:a.n]
# the same TFLite Micro sources and reference kernels, compiled for the Mac, on the same inputs
import subprocess, tempfile
with tempfile.TemporaryDirectory() as td:
    X[idx].tofile(td + "/in.bin")
    subprocess.run([a.host_tflm, a.tflite, td + "/in.bin", td + "/out.bin"], check=True, capture_output=True)
    HT = np.fromfile(td + "/out.bin", np.int8).reshape(len(idx), -1)
exact_h = 0
t0 = time.time(); cyc = []; exact = 0; exact_k = [0, 0, 0]; maxdiff = 0; bad = []; ok_b = ok_m = 0; errs = 0
for k, i in enumerate(idx):
    for attempt in range(3):
        try: out, c = dev.run(X[i].tobytes()); break
        except IOError as e: errs += 1; dev.s.reset_input_buffer(); time.sleep(0.2)
    else: raise SystemExit("device failed on clip %d" % i)
    b = np.frombuffer(out, np.int8); m = mac(X[i])
    exact_h += int(np.array_equal(b, HT[k]))
    for k in range(3):
        mk = m if k == 0 else mac(X[i], k)
        exact_k[k] += int(np.array_equal(b, mk))
        if k == 0: maxdiff = max(maxdiff, int(np.abs(b.astype(int) - mk).max()))
    if np.array_equal(b, m): exact += 1
    else: bad.append(int(i))
    ok_b += int(np.argmax(b) == Y[i]); ok_m += int(np.argmax(m) == Y[i]); cyc.append(c)
cyc = np.array(cyc)
res = dict(model=a.model, kernels="cmsis" if info["cmsis"] else "ref", tag=a.tag, n=len(idx), seed=a.seed, bit_exact_vs_tflm_mac=exact_h, bit_exact=exact, bit_exact_by_litert_mode=dict(zip(MODES, exact_k)), max_abs_diff_vs_ref=maxdiff, mismatch_idx=bad[:20],
           acc_board=ok_b / len(idx), acc_mac_same_subset=ok_m / len(idx), cycles_median=int(np.median(cyc)), cycles_worst=int(cyc.max()),
           cycles_min=int(cyc.min()), us_median=float(np.median(cyc) / 200), us_worst=float(cyc.max() / 200), retries=errs,
           arena_used=info["arena_used"], model_bytes=info["model_bytes"], seconds=round(time.time() - t0, 1))
os.makedirs(a.out, exist_ok=True)
json.dump(res, open(os.path.join(a.out, "%s-%s-%s.json" % (a.model, res["kernels"], a.tag or "run")), "w"), indent=1)
np.save(os.path.join(a.out, "%s-%s-%s-cycles.npy" % (a.model, res["kernels"], a.tag or "run")), cyc)
print("RESULT " + json.dumps(res))
