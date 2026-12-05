#!/usr/bin/env python3
"""Train a small 1-D CNN on files recorded with capture.py, quantize it with TI's NPU-style
8-bit quantization-aware training, export the ONNX file TI's Neural Network Compiler (NNC)
takes, and write held-out test vectors for checking it on the board.

Same recipe as the room-occupancy models (mspm0g3507/mcu-bench/edgeai/tools/train.py):
float training, then TI's TINPUTinyMLQATFxModule, convert, export, constant-fold with fold.py.

  python train.py OUTDIR session1.csv session2.csv session3.csv
  python train.py OUTDIR *.csv --channels ax,ay,az --window 128 --stride 32 --gen-c

Writes to OUTDIR: windows.npz, model_tinpu_int8.onnx, result.json (accuracy, confusion matrix,
which segments went to test), labels.h (class names, input scale), test_vectors.h (held-out
windows, true label, the class and logits onnxruntime gives). With --gen-c also the plain-C
model from the occupancy work's gen_c.py, checked against onnxruntime on every test window.

Split: whole recorded segments, never windows, so no test window shares a sample with training
(the rule is dslib.split_segments: last segment of each class is test, the one before is val).

Tested with: Python 3.12.13, torch 2.2.2 (CPU), numpy 1.26.4, onnx 1.22.0, onnxruntime 1.23.2,
TI tinyml_torchmodelopt 1.5.0 (installed with --no-deps; see the occupancy README for why).
"""
import argparse
import json
import os
import subprocess
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
EDGE = os.path.join(ROOT, "mspm0g3507/mcu-bench/edgeai/tools")
sys.path.insert(0, HERE)
import dslib  # noqa: E402

# (cout, kernel, maxpool after). Channel counts multiples of 4, kernels 3 or 5, last layer
# input 16 or more: TI's NPU configuration rules, as in the occupancy models.
SPECS = {
    "tiny": [(8, 5, True), (16, 3, False)],                                   # like occ_cnn_500
    "small": [(8, 5, False), (8, 5, True), (16, 3, False), (16, 3, False)],   # like occ_cnn_2k
}


def build_windows(files, channels, window, stride, trim_start, trim_end):
    segs = []
    names = None
    for p in files:
        n, rows = dslib.read_capture(p)
        names = names or n
        if n != names:
            raise SystemExit(f"{p}: columns differ from the first file")
        for s in dslib.segments(rows):
            segs.append(dict(s, file=p, rows=rows, keep=dslib.trim(rows, s, trim_start, trim_end)))
    split = dslib.split_segments(segs)
    col = [names.index(c) for c in channels]
    labels = sorted({s["label"] for s in segs if s["label"] != dslib.NONE})
    out = {sp: ([], []) for sp in ("train", "val", "test")}
    seg_info = []
    for k, s in enumerate(segs):
        if s["label"] == dslib.NONE or k not in split:
            continue
        idx = list(s["keep"])
        data = np.array([[s["rows"][i][1][j] for j in col] for i in idx], dtype=np.float32)
        nw = dslib.count_windows(len(idx), window, stride)
        for w in range(nw):
            out[split[k]][0].append(data[w * stride: w * stride + window].T)       # (channels, time)
            out[split[k]][1].append(labels.index(s["label"]))
        seg_info.append(dict(file=os.path.basename(s["file"]), label=s["label"], split=split[k], windows=nw))
    arr = {}
    for sp, (x, y) in out.items():
        arr[f"{sp}_x"] = np.array(x, dtype=np.float32).reshape(-1, len(channels), window, 1)
        arr[f"{sp}_y"] = np.array(y, dtype=np.int64)
    return arr, labels, seg_info


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("outdir")
    ap.add_argument("files", nargs="+")
    ap.add_argument("--channels", default="ax,ay,az", help="columns to use (default ax,ay,az)")
    ap.add_argument("--window", type=int, default=128)
    ap.add_argument("--stride", type=int, default=32)
    ap.add_argument("--trim-start", type=float, default=1.0)
    ap.add_argument("--trim-end", type=float, default=0.5)
    ap.add_argument("--scale", type=float, default=16384.0, help="divide raw counts by this (16384: BMI160 counts per g at +-2 g)")
    ap.add_argument("--model", choices=sorted(SPECS), default="tiny")
    ap.add_argument("--epochs", type=int, default=60)
    ap.add_argument("--qat-epochs", type=int, default=20)
    ap.add_argument("--vectors-per-class", type=int, default=5)
    ap.add_argument("--gen-c", action="store_true", help="also write the plain-C model and check it against onnxruntime")
    a = ap.parse_args()

    import torch
    import torch.nn as nn
    import onnxruntime as ort
    # torch 2.2.2 (the last Intel-Mac build) lacks this API; TI's code only uses it as a guard.
    if not hasattr(torch.compiler, "is_compiling"):
        torch.compiler.is_compiling = lambda: False
    _onnx_export = torch.onnx.export

    def _export_no_dynamo(*args, **kw):            # torch 2.2.2's exporter has no 'dynamo' argument
        kw.pop("dynamo", None)
        return _onnx_export(*args, **kw)
    torch.onnx.export = _export_no_dynamo
    from tinyml_torchmodelopt.quantization import TINPUTinyMLQATFxModule, TinyMLQConfigType

    torch.manual_seed(0)
    np.random.seed(0)
    torch.set_num_threads(4)
    os.makedirs(a.outdir, exist_ok=True)
    channels = a.channels.split(",")
    d, labels, seg_info = build_windows(a.files, channels, a.window, a.stride, a.trim_start, a.trim_end)
    for k in [k for k in d if k.endswith("_x")]:
        d[k] = d[k] / a.scale
    np.savez_compressed(os.path.join(a.outdir, "windows.npz"), **d)
    ncls, cin, T = len(labels), len(channels), a.window
    counts = {sp: np.bincount(d[f"{sp}_y"], minlength=ncls).tolist() for sp in ("train", "val", "test")}
    print("classes", labels, "windows per class", counts, flush=True)
    if min(counts["train"]) == 0 or min(counts["test"]) == 0:
        raise SystemExit("every class needs windows in train and test: record at least two sessions of each (check.py shows the split)")

    class Net(nn.Module):
        def __init__(self, spec):
            super().__init__()
            layers = [nn.BatchNorm2d(cin)]
            c = cin
            for cout, k, pool in spec:
                layers += [nn.Conv2d(c, cout, (k, 1), padding=(k // 2, 0)), nn.BatchNorm2d(cout), nn.ReLU()]
                if pool:
                    layers += [nn.MaxPool2d((3, 1), stride=(2, 1), padding=(1, 0))]
                c = cout
            layers += [nn.AdaptiveAvgPool2d((1, 1)), nn.Flatten(), nn.Linear(c, ncls)]
            self.body = nn.Sequential(*layers)

        def forward(self, x):
            return self.body(x)

    def run_epochs(model, opt, X, Y, epochs, wts, bs=64, sched=None):
        lossf = nn.CrossEntropyLoss(weight=wts)
        for _ in range(epochs):
            model.train()
            perm = torch.randperm(len(X))
            for i in range(0, len(X), bs):
                idx = perm[i:i + bs]
                opt.zero_grad()
                lossf(model(X[idx]), Y[idx]).backward()
                opt.step()
            if sched:
                sched.step()

    def acc(model, X, Y):
        model.eval()
        with torch.no_grad():
            return (model(X).argmax(1) == Y).float().mean().item()

    Xtr, Ytr = torch.tensor(d["train_x"]), torch.tensor(d["train_y"])
    Xte, Yte = d["test_x"], d["test_y"]
    cnt = np.bincount(d["train_y"], minlength=ncls)
    wts = torch.tensor((cnt.sum() / np.maximum(cnt, 1)) ** 0.5, dtype=torch.float32)
    wts /= wts.mean()
    spec = SPECS[a.model]
    model = Net(spec)
    t0 = time.time()
    opt = torch.optim.Adam(model.parameters(), 2e-3)
    run_epochs(model, opt, Xtr, Ytr, a.epochs, wts, sched=torch.optim.lr_scheduler.CosineAnnealingLR(opt, a.epochs))
    t_float = time.time() - t0
    float_acc = acc(model, torch.tensor(Xte), torch.tensor(Yte))
    ex = torch.rand((1, cin, T, 1))
    qcfg = TinyMLQConfigType(weight_bitwidth=8, activation_bitwidth=8, auto_quantization=False)
    qmodel = TINPUTinyMLQATFxModule(model, example_inputs=ex, qconfig_type=qcfg, total_epochs=a.qat_epochs)
    t1 = time.time()
    opt = torch.optim.Adam(qmodel.parameters(), 2e-4)
    run_epochs(qmodel, opt, Xtr, Ytr, a.qat_epochs, wts)
    t_qat = time.time() - t1
    qmodel.eval()
    qmodel = qmodel.convert()
    raw = os.path.join(a.outdir, "model_tinpu_int8_unsimplified.onnx")
    onnx_path = os.path.join(a.outdir, "model_tinpu_int8.onnx")
    qmodel.export(ex, raw, input_names=["input"], simplify=False)
    subprocess.run([sys.executable, os.path.join(EDGE, "fold.py"), raw, onnx_path], check=True)
    os.remove(raw)
    sess = ort.InferenceSession(onnx_path)
    logits = np.concatenate([sess.run(None, {"input": Xte[i:i + 1]})[0] for i in range(len(Xte))])
    preds = logits.argmax(1)
    cm = np.zeros((ncls, ncls), int)
    for t_, p_ in zip(Yte, preds):
        cm[t_, p_] += 1
    int8_acc = float((preds == Yte).mean())
    res = dict(labels=labels, channels=channels, window=T, stride=a.stride, scale=a.scale, model=a.model, spec=spec,
               windows=counts, float_test_acc=float_acc, int8_onnx_test_acc=int8_acc, confusion_int8=cm.tolist(),
               train_seconds_float=round(t_float, 1), train_seconds_qat=round(t_qat, 1), segments=seg_info,
               onnx_bytes=os.path.getsize(onnx_path), files=[os.path.basename(f) for f in a.files])
    json.dump(res, open(os.path.join(a.outdir, "result.json"), "w"), indent=1)
    print(f"float test accuracy {float_acc:.4f}, int8 (onnxruntime) {int8_acc:.4f}, confusion {cm.tolist()}", flush=True)

    # Held-out test vectors: up to N per class, spread across the test set.
    rng = np.random.default_rng(0)
    sel = []
    for c in range(ncls):
        idx = np.where(Yte == c)[0]
        sel += list(np.sort(rng.choice(idx, min(a.vectors_per_class, len(idx)), replace=False)))
    lines = ["/* Held-out test windows from tools/dataset/train.py: whole recorded segments the model never saw.",
             f" * x: input already divided by {a.scale:g}, float [channel][sample]; channels {', '.join(channels)}; {T} samples.",
             " * label: true class. expected_class, expected_logits: what onnxruntime gives for the int8 ONNX model.",
             " * A board build compiled from the same ONNX file must give the same class (and, with NNC, the same logits). */",
             "#ifndef DS_TEST_VECTORS_H_", "#define DS_TEST_VECTORS_H_", "#include <stdint.h>",
             f"#define DS_NUM_TEST_VECTORS {len(sel)}", f"#define DS_IN_CHANNELS {cin}", f"#define DS_IN_SAMPLES {T}",
             f"#define DS_NUM_CLASSES {ncls}",
             f"static const float ds_test_x[{len(sel)}][{cin * T}] = {{"]
    for i in sel:
        lines.append("  { " + ", ".join(repr(float(v)) + "f" for v in Xte[i].ravel()) + " },")
    lines.append("};")
    lines.append(f"static const uint8_t ds_test_label[{len(sel)}] = {{ " + ", ".join(str(int(Yte[i])) for i in sel) + " };")
    lines.append(f"static const uint8_t ds_test_expected_class[{len(sel)}] = {{ " + ", ".join(str(int(preds[i])) for i in sel) + " };")
    lines.append(f"static const int8_t ds_test_expected_logits[{len(sel)}][{ncls}] = {{ " +
                 ", ".join("{" + ", ".join(str(int(v)) for v in logits[i]) + "}" for i in sel) + " };")
    lines.append("#endif")
    open(os.path.join(a.outdir, "test_vectors.h"), "w").write("\n".join(lines) + "\n")
    open(os.path.join(a.outdir, "labels.h"), "w").write(
        "/* Class names in model output order, and the input scale, from tools/dataset/train.py. */\n"
        "#ifndef DS_LABELS_H_\n#define DS_LABELS_H_\n"
        f"#define DS_INPUT_SCALE {a.scale:g}f\n"
        f"static const char *const ds_labels[{ncls}] = {{ " + ", ".join(f'"{l}"' for l in labels) + " };\n#endif\n")
    print(f"test vectors: {len(sel)} written; true {[int(Yte[i]) for i in sel]}, expected {[int(preds[i]) for i in sel]}")

    if a.gen_c:
        P = "ds_model"
        subprocess.run([sys.executable, os.path.join(EDGE, "gen_c.py"), onnx_path, P, a.outdir], check=True)
        harness = os.path.join(a.outdir, "_host_main.c")
        U = P.upper()
        open(harness, "w").write(f"""#include <stdio.h>
#include <stdlib.h>
#include "{P}.h"
int main(int argc, char **argv) {{
    FILE *f = fopen(argv[1], "rb"); int n = atoi(argv[2]);
    float x[{U}_IN_CHANNELS * {U}_IN_SAMPLES]; int8_t lg[{U}_NUM_CLASSES];
    for (int i = 0; i < n; i++) {{
        if (fread(x, sizeof(float), {U}_IN_CHANNELS * {U}_IN_SAMPLES, f) == 0) return 1;
        printf("%d", {P}_run(x, lg));
        for (int k = 0; k < {U}_NUM_CLASSES; k++) printf(" %d", lg[k]);
        printf("\\n");
    }}
    return 0;
}}
""")
        xbin, exe = os.path.join(a.outdir, "_x.bin"), os.path.join(a.outdir, "_host")
        Xte.reshape(len(Xte), -1).astype(np.float32).tofile(xbin)
        subprocess.run(["cc", "-O2", "-ffp-contract=off", "-Wall", "-I", a.outdir, harness,
                        os.path.join(a.outdir, P + ".c"), "-o", exe], check=True)
        got = subprocess.run([exe, xbin, str(len(Xte))], capture_output=True, text=True, check=True).stdout.split("\n")
        got = np.array([[int(v) for v in ln.split()] for ln in got if ln.strip()])
        same = int((got[:, 1:] == logits.astype(np.int64)).all(1).sum())
        print(f"plain C: logits identical to onnxruntime on {same} of {len(Xte)} test windows")
        res["plain_c_identical"] = f"{same}/{len(Xte)}"
        json.dump(res, open(os.path.join(a.outdir, "result.json"), "w"), indent=1)
        for fn in (harness, xbin, exe):
            os.remove(fn)


if __name__ == "__main__":
    main()
