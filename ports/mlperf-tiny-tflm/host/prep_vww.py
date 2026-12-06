#!/usr/bin/env python3
"""prep_vww.py <vww_96_int8.tflite> <out dir>
Visual wake words test inputs. The images and labels are the benchmark's own list (third-party/mlperf-tiny/benchmark/evaluation/datasets/vww01/y_labels.csv:
a COCO 2014 image id and 1 = person, 0 = no person). Each image is fetched from the COCO site by id (val2014 first, then train2014), squashed to 96 x 96
with PIL (bilinear, no crop) and stored as int8 = pixel - 128 (the model's input scale is 1/255 with zero point -128).
Writes vww.npz (x: N x 27648 int8, y: N) and the list of ids that could not be fetched."""
import sys, os, io, urllib.request, concurrent.futures as cf, numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "../../.."))
out = sys.argv[2]; os.makedirs(out, exist_ok=True)
rows = [l.strip().split(",") for l in open(os.path.join(REPO, "third-party/mlperf-tiny/benchmark/evaluation/datasets/vww01/y_labels.csv")) if l.strip()]
ids = [r[0].replace(".bin", "") for r in rows]; lab = [int(r[2]) for r in rows]
def get(i):
    for split in ("val2014", "train2014"):
        u = "http://images.cocodataset.org/%s/COCO_%s_%s.jpg" % (split, split, i)
        try:
            with urllib.request.urlopen(u, timeout=30) as r: return i, r.read()
        except Exception: pass
    return i, None
X, Y, miss = [], [], []
with cf.ThreadPoolExecutor(8) as ex:
    for (i, d), y in zip(ex.map(get, ids), lab):
        if d is None: miss.append(i); continue
        im = Image.open(io.BytesIO(d)).convert("RGB").resize((96, 96), Image.BILINEAR)
        X.append((np.asarray(im, dtype=np.int16) - 128).astype(np.int8).reshape(-1)); Y.append(y)
np.savez_compressed(os.path.join(out, "vww.npz"), x=np.stack(X), y=np.array(Y))
print("images", len(X), "person", int(sum(Y)), "missing", miss)
