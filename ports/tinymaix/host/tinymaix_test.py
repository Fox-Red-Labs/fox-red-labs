#!/usr/bin/env python3
"""Send MNIST test images to the board and compare each class (and the ten output floats) with TinyMaix built for the Mac from
the same source (out/host_ref).
python3 host/tinymaix_test.py --port /dev/cu.usbmodem<serial>1 --images <t10k-images-idx3-ubyte> --labels <t10k-labels-idx1-ubyte> [--n 200] [--seed 1] [--log logs/run1]
The images are --n of MNIST's 10,000 test images starting at --offset (public set, not in the repo), sent in a seeded random order.
Ends 'TINYMAIX CHECK: PASS' when every class agrees."""
import argparse, json, os, struct, subprocess, sys, time, statistics
import numpy as np, serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True); ap.add_argument("--images", required=True); ap.add_argument("--labels", required=True)
ap.add_argument("--n", type=int, default=200); ap.add_argument("--offset", type=int, default=0, help="first test image used"); ap.add_argument("--seed", type=int, default=1); ap.add_argument("--log")
a = ap.parse_args()
here = os.path.dirname(os.path.abspath(__file__))
img = np.frombuffer(open(a.images, "rb").read(), np.uint8, offset=16).reshape(-1, 784)[a.offset:a.offset + a.n]
lab = np.frombuffer(open(a.labels, "rb").read(), np.uint8, offset=8)[a.offset:a.offset + a.n]
order = np.random.RandomState(a.seed).permutation(a.n)
img, lab = img[order], lab[order]

ref = subprocess.run([os.path.join(here, "..", "out", "host_ref")], input=img.tobytes(), capture_output=True, check=True).stdout.decode().split("\n")
ref = [r.split() for r in ref if r]
assert len(ref) == a.n, f"reference gave {len(ref)} lines"
ref_cls = np.array([int(r[0]) for r in ref]); ref_f = [[int(x, 16) for x in r[1:]] for r in ref]

ser = serial.Serial(a.port, 921600, timeout=3)
ser.reset_input_buffer()
def ask(req):
    t0 = time.perf_counter(); ser.write(req); r = ser.read(45); dt = time.perf_counter() - t0
    if len(r) != 45: raise SystemExit(f"timeout: got {len(r)} of 45 bytes after {req[:1]!r}")
    return r[0], struct.unpack("<I", r[1:5])[0], list(struct.unpack("<10I", r[5:])), dt

c, load, _, _ = ask(b"P")
assert c == ord("K"), "no ping answer"
assert load == 0, f"tm_load returned {load}"
cls, cyc, lat, fl = [], [], [], []
for i in range(a.n):
    c, n, f, dt = ask(b"I" + img[i].tobytes()); cls.append(c); cyc.append(n); fl.append(f); lat.append(dt)
cls = np.array(cls); cyc = np.array(cyc)
same_cls = int((cls == ref_cls).sum()); same_f = sum(fl[i] == ref_f[i] for i in range(a.n)); correct = int((cls == lab).sum())
for i in range(a.n):
    if fl[i] != ref_f[i]:
        d = [(k, f"{fl[i][k]:08x}", f"{ref_f[i][k]:08x}") for k in range(10) if fl[i][k] != ref_f[i][k]]
        print(f"image {int(order[i]) + a.offset}: board vs Mac float bits differ at (index, board, Mac) {d}; class {cls[i]} on both")
_, sp, _, _ = ask(b"S")
res = dict(n=a.n, offset=a.offset, seed=a.seed, agree_class=same_cls, agree_floats_bitwise=same_f, correct_vs_labels=correct, accuracy=correct / a.n,
           accuracy_mac=float((ref_cls == lab).mean()), cycles_median=int(np.median(cyc)), cycles_min=int(cyc.min()), cycles_max=int(cyc.max()),
           cycles_mean=float(cyc.mean()), latency_median_ms=statistics.median(lat) * 1000, stack_peak_bytes=sp,
           mismatches=[int(order[i]) + a.offset for i in np.nonzero(cls != ref_cls)[0]])
print(f"{same_cls}/{a.n} classes agree with TinyMaix on the Mac, {same_f}/{a.n} output vectors identical bit for bit; "
      f"accuracy vs labels board {correct/a.n:.4f} (Mac {(ref_cls==lab).mean():.4f})")
print(f"tm_run cycles median {int(np.median(cyc))} min {cyc.min()} max {cyc.max()} ({np.median(cyc)/32000:.2f} ms at 32 MHz); round trip median {statistics.median(lat)*1000:.1f} ms; stack peak {sp} bytes")
ok = same_cls == a.n
print("TINYMAIX CHECK: " + ("PASS" if ok else "FAIL"))
if a.log: json.dump(res, open(a.log + ".json", "w"), indent=1)
sys.exit(0 if ok else 1)
