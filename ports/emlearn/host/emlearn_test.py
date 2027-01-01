#!/usr/bin/env python3
"""Send every digits test vector to the board, compare each class with scikit-learn's (and emlearn's own Mac build of the same C code).
python3 host/emlearn_test.py --port /dev/cu.usbmodem<serial>1 [--log logs/run1] ; ends 'EMLEARN CHECK: PASS' on 100 percent agreement."""
import argparse, json, struct, sys, time, statistics, numpy as np, serial, os

ap = argparse.ArgumentParser(); ap.add_argument("--port", required=True); ap.add_argument("--log"); ap.add_argument("--seed", type=int, default=0, help="order of the test vectors (0 = as stored)"); a = ap.parse_args()
here = os.path.dirname(os.path.abspath(__file__))
t = np.load(os.path.join(here, "testset.npz"))
order = np.random.RandomState(a.seed).permutation(len(t["y"])) if a.seed else np.arange(len(t["y"]))
X, y = t["X"][order], t["y"][order]
ser = serial.Serial(a.port, 921600, timeout=2)
ser.reset_input_buffer()

def ask(req, n=5):
    ser.write(req); r = ser.read(n)
    if len(r) != n: raise SystemExit(f"timeout: got {len(r)} of {n} bytes after {req[:1]!r}")
    return r[0], struct.unpack("<I", r[1:])[0]

c, hz = ask(b"P")
assert c == ord("K"), "no ping answer"
hz = hz or 32_000_000     # images built before the board reported its clock answered 0: they were the L1306 at 32 MHz
res = {}
for tag, key, name in ((b"R", "rf", "forest"), (b"M", "mlp", "mlp")):
    py = t["pred_" + key][order]; em = t["em_" + key][order]
    cls, cyc, lat = [], [], []
    for i in range(len(X)):
        t0 = time.perf_counter(); c, n = ask(tag + X[i].tobytes()); lat.append(time.perf_counter() - t0)
        cls.append(c); cyc.append(n)
    cls = np.array(cls); cyc = np.array(cyc)
    agree_py = int((cls == py).sum()); agree_em = int((cls == em).sum()); correct = int((cls == y).sum())
    res[key] = dict(n=len(X), agree_sklearn=agree_py, agree_emlearn_mac=agree_em, correct_vs_labels=correct,
                    accuracy_board=correct / len(X), accuracy_sklearn=float((py == y).mean()),
                    cycles_median=int(np.median(cyc)), cycles_min=int(cyc.min()), cycles_max=int(cyc.max()), cycles_mean=float(cyc.mean()),
                    latency_median_ms=statistics.median(lat) * 1000,
                    mismatches=[int(order[i]) for i in np.nonzero(cls != py)[0]])
    print(f"{name}: {agree_py}/{len(X)} agree with scikit-learn, {agree_em}/{len(X)} with emlearn on the Mac; accuracy board {correct/len(X):.4f} "
          f"(scikit-learn {(py == y).mean():.4f}); cycles median {int(np.median(cyc))} min {cyc.min()} max {cyc.max()} "
          f"({np.median(cyc)/(hz/1000):.3f} ms at {hz/1e6:g} MHz); round trip median {statistics.median(lat)*1000:.1f} ms")
_, sp = ask(b"S"); res["stack_peak_bytes"] = sp
print(f"stack peak {sp} bytes")
ok = all(res[k]["agree_sklearn"] == res[k]["n"] and res[k]["agree_emlearn_mac"] == res[k]["n"] for k in ("rf", "mlp"))
print("EMLEARN CHECK: " + ("PASS" if ok else "FAIL"))
if a.log: json.dump(res, open(a.log + ".json", "w"), indent=1)
sys.exit(0 if ok else 1)
