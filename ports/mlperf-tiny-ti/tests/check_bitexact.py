#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Check every result line one runner run recorded against a second path through the same model.

The runner (host/run_runner.py) drove a device and saved results.json. This script takes the same input files, builds
the int8 input tensors itself (numpy), runs them through ports/mlperf-tiny-tflm/host/host_tflm (the same TFLM sources and
reference kernels, a different program with no benchmark layer in it), formats the outputs the way the benchmark layer
does, and compares. It proves the layer's input handling, result formatting and the serial path; it is not a second
implementation of the kernels.

  check_bitexact.py <kws|ic|vww|ad> <folder with y_labels.csv and the .bin files> <results.json> <host_tflm> <model.tflite>

Prints one JSON line: entries compared, how many are equal to the third decimal, the largest difference. Exit 0 when
all are equal, 1 otherwise. Needs numpy.
"""
import csv, json, os, subprocess, sys, tempfile
import numpy as np

# (input scale, input zero point, output scale, output zero point), read from the model files with LiteRT on 2026-12-14
Q = {"kws": (0.5847029089927673, 83, 0.00390625, -128), "ad": (0.3910152316093445, 89, 0.36449846625328064, 96),
     "ic": (1.0, -128, 0.00390625, -128), "vww": (0.003921568859368563, -128, 0.00390625, -128)}
IN = {"kws": 490, "ad": 640, "ic": 3072, "vww": 27648}
OUT = {"kws": 12, "ad": 640, "ic": 10, "vww": 2}
f32 = np.float32

def main():
    model, folder, results, host_tflm, tflite = sys.argv[1:6]
    isc, izp, osc, ozp = Q[model]
    rows = [[c.strip() for c in r] for r in csv.reader(open(os.path.join(folder, "y_labels.csv"))) if r]
    got = [r for r in json.load(open(results)) if isinstance(r, dict) and "infer" in r and "file" in r]
    tensors, floats, names = [], [], []
    files_needed = []
    for g in got:                      # the run may hold fewer files than the list (a --limit run)
        if not files_needed or files_needed[-1] != g["file"]: files_needed.append(g["file"])
    by_name = {r[0]: r for r in rows}
    for name in files_needed:
        raw = open(os.path.join(folder, name), "rb").read()
        if model == "kws":
            tensors.append(np.frombuffer(raw, np.int8)); names.append(name)
        elif model in ("ic", "vww"):
            tensors.append((np.frombuffer(raw, np.uint8).astype(np.int16) - 128).astype(np.int8)); names.append(name)
        else:                          # ad: windows of `bytes_to_send` bytes every `stride` bytes, float32 little-endian
            width, stride = int(by_name[name][3]), int(by_name[name][4])
            start = 0
            while start + width <= len(raw):
                x = np.frombuffer(raw[start:start + width], "<f4")
                q = x / f32(isc)
                r = np.trunc(np.where(q < 0, q - f32(0.5), q + f32(0.5))).astype(np.int64) + izp
                tensors.append(np.clip(r, -128, 127).astype(np.int8)); floats.append(x); names.append(name)
                start += stride
    if len(tensors) != len(got):
        print(json.dumps({"model": model, "error": "run has %d results, inputs make %d" % (len(got), len(tensors))})); return 1
    with tempfile.TemporaryDirectory() as t:
        np.concatenate(tensors).tofile(os.path.join(t, "in.bin"))
        subprocess.run([host_tflm, tflite, os.path.join(t, "in.bin"), os.path.join(t, "out.bin")], check=True, stderr=subprocess.DEVNULL)
        out = np.fromfile(os.path.join(t, "out.bin"), np.int8).reshape(len(tensors), OUT[model])
    equal, worst, first_bad = 0, 0, None
    for i, g in enumerate(got):
        deq = (out[i].astype(np.int32) - ozp).astype(f32) * f32(osc)
        if model == "ad":
            d = deq - floats[i]
            mse = np.cumsum(d * d, dtype=f32)[-1] / f32(640)        # summed in order, in float32, as the C code does
            want = [int(float(mse) * 1000.0 + 0.5)]
        elif model == "kws":
            want = [int(float(v) * 1000.0) for v in deq]            # the reference port cuts the digits off
        else:
            want = [int(float(v) * 1000.0 + 0.5) for v in deq]
        have = [int(round(float(v) * 1000.0)) for v in g["infer"]["results"]]
        diff = max(abs(a - b) for a, b in zip(want, have)) if len(want) == len(have) else 10**9
        if diff == 0: equal += 1
        elif first_bad is None: first_bad = {"file": names[i], "index": i, "want": want[:12], "have": have[:12]}
        worst = max(worst, diff)
    print(json.dumps({"model": model, "entries": len(got), "equal_to_third_decimal": equal,
                      "largest_difference_in_thousandths": worst, "first_difference": first_bad}))
    return 0 if equal == len(got) else 1

if __name__ == "__main__":
    sys.exit(main())
