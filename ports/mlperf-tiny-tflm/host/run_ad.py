#!/usr/bin/env python3
"""run_ad.py --port P --tflite F --data ad.npz --files N --out DIR [--seed S] [--tag T] [--baud B]
Anomaly detection. Sends every window (196 per file, 640 int8 values) of N files (a seeded random subset, or all with --files 0) to the board, compares
each output tensor with LiteRT on the Mac, and scores each file as the mean over its windows of the mean squared error between the float feature
window and the dequantized output tensor (the method of the benchmark's 03_tflite_test.py). AUC is computed per machine id and averaged, and over all files."""
import argparse, json, os, sys, time
import numpy as np
from sklearn.metrics import roc_auc_score
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dev import Dev
from ai_edge_litert.interpreter import Interpreter, OpResolverType
ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True); ap.add_argument("--tflite", required=True); ap.add_argument("--data", required=True)
ap.add_argument("--files", type=int, default=60); ap.add_argument("--seed", type=int, default=1)
ap.add_argument("--host-tflm", required=True); ap.add_argument("--out", required=True); ap.add_argument("--tag", default=""); ap.add_argument("--baud", type=int, default=2000000)
a = ap.parse_args()
D = np.load(a.data); X, XF, FI, LAB, MID = D["x"], D["xf"], D["file_idx"], D["label"], D["machine_id"]
MODES = ["BUILTIN_REF", "BUILTIN_WITHOUT_DEFAULT_DELEGATES", "AUTO"]
its = []
for m in MODES:
    t = Interpreter(a.tflite, experimental_op_resolver_type=getattr(OpResolverType, m)); t.allocate_tensors(); its.append(t)
ii, oi = its[0].get_input_details()[0], its[0].get_output_details()[0]
osc, ozp = oi["quantization"]
def mac(x, k):
    t = its[k]; t.set_tensor(ii["index"], x.reshape(ii["shape"])); t.invoke(); return t.get_tensor(oi["index"]).reshape(-1).copy()
nf = len(LAB)
files = np.random.RandomState(a.seed).permutation(nf)
if a.files: files = files[:a.files]
files = np.sort(files)
import subprocess, tempfile
widx = np.nonzero(np.isin(FI, files))[0]
with tempfile.TemporaryDirectory() as td:
    X[widx].tofile(td + "/in.bin")
    subprocess.run([a.host_tflm, a.tflite, td + "/in.bin", td + "/out.bin"], check=True, capture_output=True)
    HT = dict(zip(widx.tolist(), np.fromfile(td + "/out.bin", np.int8).reshape(len(widx), -1)))
exact_h = 0
dev = Dev(a.port, a.baud); info = dev.info(); assert info["ready"] and info["in_bytes"] == 640, info
t0 = time.time(); cyc = []; exact_k = [0, 0, 0]; nwin = 0; retries = 0
sc_b = {}; sc_m = {k: {} for k in range(3)}; maxdiff = 0
for f in files:
    idx = np.nonzero(FI == f)[0]; eb, em = [], [[], [], []]
    for i in idx:
        for attempt in range(3):
            try: out, c = dev.run(X[i].tobytes()); break
            except IOError: retries += 1; dev.s.reset_input_buffer(); time.sleep(0.2)
        else: raise SystemExit("device failed on window %d" % i)
        b = np.frombuffer(out, np.int8); cyc.append(c); nwin += 1; exact_h += int(np.array_equal(b, HT[int(i)]))
        fb = (b.astype(np.float32) - ozp) * osc
        eb.append(float(np.mean((XF[i] - fb) ** 2)))
        for k in range(3):
            m = mac(X[i], k); exact_k[k] += int(np.array_equal(b, m))
            if k == 0: maxdiff = max(maxdiff, int(np.abs(b.astype(int) - m).max()))
            em[k].append(float(np.mean((XF[i] - (m.astype(np.float32) - ozp) * osc) ** 2)))
    sc_b[int(f)] = float(np.mean(eb))
    for k in range(3): sc_m[k][int(f)] = float(np.mean(em[k]))
def auc(sc):
    fl = sorted(sc); y = LAB[fl]; s = [sc[f] for f in fl]
    per = []
    for mid in sorted(set(MID[fl])):
        sel = [j for j, f in enumerate(fl) if MID[f] == mid]
        if len(set(y[sel])) == 2: per.append(roc_auc_score(y[sel], [s[j] for j in sel]))
    return (roc_auc_score(y, s) if len(set(y)) == 2 else None), (float(np.mean(per)) if per else None)
cyc = np.array(cyc)
ab = auc(sc_b)
res = dict(model="ad", kernels="cmsis" if info["cmsis"] else "ref", tag=a.tag, files=len(files), windows=nwin, seed=a.seed, anomalous_files=int(LAB[files].sum()),
           bit_exact_vs_tflm_mac=exact_h, bit_exact=exact_k[0], bit_exact_by_litert_mode=dict(zip(MODES, exact_k)), max_abs_diff_vs_ref=maxdiff,
           auc_all_files_board=ab[0], auc_mean_per_id_board=ab[1],
           auc_all_files_mac_ref=auc(sc_m[0])[0], auc_mean_per_id_mac_ref=auc(sc_m[0])[1], auc_all_files_mac_auto=auc(sc_m[2])[0],
           cycles_median=int(np.median(cyc)), cycles_worst=int(cyc.max()), cycles_min=int(cyc.min()),
           us_median=float(np.median(cyc) / 200), us_worst=float(cyc.max() / 200), retries=retries,
           arena_used=info["arena_used"], model_bytes=info["model_bytes"], seconds=round(time.time() - t0, 1))
os.makedirs(a.out, exist_ok=True)
json.dump(res, open(os.path.join(a.out, "ad-%s-%s.json" % (res["kernels"], a.tag or "run")), "w"), indent=1)
np.save(os.path.join(a.out, "ad-%s-%s-cycles.npy" % (res["kernels"], a.tag or "run")), cyc)
print("RESULT " + json.dumps(res))
