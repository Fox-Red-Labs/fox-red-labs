#!/usr/bin/env python3
"""Frozen evaluation protocol for the room-occupancy models.

What it fixes before any number is read:
  dataset   UCI 864, Room Occupancy Estimation (CC BY 4.0; credit Singh and Chaudhari and the UCI repository); the CSV's
            sha256 is written into the record and must match --data-sha when given
  input     four channels S1_Light, S1_Sound, S5_CO2, S6_PIR, raw sensor values, windows of 32 rows (one row every
            30 s), channels first, TI's (N, 4, 32, 1) layout; the exported int8 model scales its own input
  label     Room_Occupancy_Count (0 to 3 people) at the newest row of the window
  model     the ONNX file's sha256, written into the record
  split     "block": the original split (contiguous 96-row blocks, 70/15/15, stratified by the block's largest count,
            seed 1), to reproduce the published figures; it keeps test blocks from the same room and days as training.
            "day": whole days held out (default test days 2018/01/10 and 2018/01/11: the occupied January day, two
            weeks after the December training days, plus one empty day), so no test window shares a day with
            training. The split is decided by this file, before any model is trained on it.
  metrics   accuracy, balanced accuracy (mean recall over the classes present in the test set), per-class recall,
            confusion matrix; definitions are written into the record
  checks    tools/dataset/evalchecks.py: train and test share no group; windows match the model's input; every
            window has a label in 0..3

What it cannot fix: the dataset is one room. No split here tells you the accuracy in another room; that needs a
recording there (docs/guides/collect-a-dataset.md). A model trained on the block split and then scored on held-out
days is contaminated (its training saw those days); for the day protocol train a fresh model on the split this
file writes (--write-npz), with mspm0g3507/mcu-bench/edgeai/tools/train.py, then score that model.

Runs with numpy, pandas and onnxruntime (the ~/tinyml-bench/venv of the original training run has them):
  ~/tinyml-bench/venv/bin/python tools/dataset/eval_occupancy.py --data ~/tinyml-bench/data/room_occupancy_864.csv \\
      --model mspm0g3507/mcu-bench/edgeai/uci-room-occupancy/occ_cnn_8k/model_tinpu_int8.onnx --split block --out record.json
  ... --split day --write-npz windows_day.npz        (then train on it, then --split day --model <new onnx>)
"""
import argparse, hashlib, json, os, sys, time
import numpy as np, pandas as pd

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import evalchecks as ec

CH = ["S1_Light", "S1_Sound", "S5_CO2", "S6_PIR"]
WIN, BLOCK, SEED, CLASSES = 32, 96, 1, [0, 1, 2, 3]
DATASET = {"name": "UCI 864 Room Occupancy Estimation", "url": "https://archive.ics.uci.edu/dataset/864/room+occupancy+estimation",
           "license": "CC BY 4.0", "credit": "Singh and Chaudhari; UCI Machine Learning Repository", "rows_expected": 10129}


def sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load(path):
    d = pd.read_csv(path)
    ts = pd.to_datetime(d.Date + " " + d.Time)
    gap = ts.diff().dt.total_seconds().fillna(0) > 120
    seg = gap.cumsum().values
    X = d[CH].values.astype(np.float32)
    y = d.Room_Occupancy_Count.values.astype(np.int64)
    return d, seg, X, y


def blocks(seg):
    """Contiguous 96-row blocks inside recording segments, as in the original prep.py."""
    block_id = np.zeros(len(seg), dtype=np.int64)
    b = 0
    for s in np.unique(seg):
        idx = np.where(seg == s)[0]
        for k in range(0, len(idx), BLOCK):
            block_id[idx[k:k + BLOCK]] = b
            b += 1
    return block_id, b


def split_block(seg, y):
    block_id, nblocks = blocks(seg)
    rng = np.random.default_rng(SEED)
    assign = np.zeros(nblocks, dtype=np.int64)
    for lab in range(4):
        blks = [i for i in range(nblocks) if y[block_id == i].max() == lab]
        rng.shuffle(blks)
        n = len(blks); ntest = max(1, round(0.15 * n)); nval = max(1, round(0.15 * n))
        for j, bi in enumerate(blks):
            assign[bi] = 2 if j < ntest else (1 if j < ntest + nval else 0)
    groups = {"train": [f"block{i}" for i in np.where(assign == 0)[0]], "val": [f"block{i}" for i in np.where(assign == 1)[0]],
              "test": [f"block{i}" for i in np.where(assign == 2)[0]]}
    unit = np.array([f"block{i}" for i in block_id])
    return unit, groups, "block"


def split_day(d, seg, test_days, val_days):
    unit = np.array([f"{dt}|seg{s}" for dt, s in zip(d.Date.values, seg)])   # a day inside one recording segment
    days = sorted(set(d.Date.values))
    test = [u for u in sorted(set(unit)) if u.split("|")[0] in test_days]
    val = [u for u in sorted(set(unit)) if u.split("|")[0] in val_days]
    train = [u for u in sorted(set(unit)) if u not in test and u not in val]
    missing = [t for t in test_days + val_days if t not in days]
    if missing:
        raise SystemExit(f"days not in the data: {missing}; the data has {days}")
    return unit, {"train": train, "val": val, "test": test}, "day"


def windows(X, y, unit, members):
    """Windows that lie wholly inside one unit (a block, or a day inside one recording segment)."""
    xs, ys, us = [], [], []
    for u in members:
        idx = np.where(unit == u)[0]
        for e in range(WIN, len(idx) + 1):
            w = idx[e - WIN:e]
            xs.append(X[w].T); ys.append(int(y[w[-1]])); us.append(u)
    if not xs:
        return np.zeros((0, len(CH), WIN, 1), np.float32), np.zeros((0,), np.int64), []
    return np.stack(xs)[:, :, :, None], np.array(ys), us


def evaluate(model_path, Xte):
    import onnxruntime as ort
    sess = ort.InferenceSession(model_path)
    inp = sess.get_inputs()[0]
    ec.check_preprocessing(inp.shape, CH, CH, WIN, WIN)
    preds = []
    for i in range(len(Xte)):
        out = sess.run(None, {inp.name: Xte[i:i + 1].astype(np.float32)})[0]
        preds.append(int(np.argmax(out)))
    return preds, inp.shape


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True); ap.add_argument("--data-sha", default=None)
    ap.add_argument("--model", default=None, help="int8 ONNX to score; omit with --write-npz to only write the split")
    ap.add_argument("--split", choices=["block", "day"], default="day")
    ap.add_argument("--test-days", default="2018/01/10,2018/01/11"); ap.add_argument("--val-days", default="2017/12/26")
    ap.add_argument("--write-npz", default=None, help="write train/val/test windows for train.py (day protocol)")
    ap.add_argument("--out", default=None, help="record JSON")
    ap.add_argument("--trained-on", default=None, help="the npz the model was trained on, to assert it is this split")
    a = ap.parse_args()

    dsha = sha(a.data)
    if a.data_sha and a.data_sha != dsha:
        raise SystemExit(f"data sha256 {dsha} is not the expected {a.data_sha}")
    d, seg, X, y = load(a.data)
    if len(d) != DATASET["rows_expected"]:
        print(f"WARN: {len(d)} rows, expected {DATASET['rows_expected']}")
    if a.split == "block":
        unit, groups, how = split_block(seg, y)
    else:
        unit, groups, how = split_day(d, seg, a.test_days.split(","), a.val_days.split(",") if a.val_days else [])
    ec.check_groups(groups["train"] + groups["val"], groups["test"])
    ec.check_groups(groups["train"], groups["val"]) if groups["val"] else None
    Xtr, ytr, _ = windows(X, y, unit, groups["train"]); Xva, yva, _ = windows(X, y, unit, groups["val"]); Xte, yte, ute = windows(X, y, unit, groups["test"])
    for name, ys in (("train", ytr), ("val", yva), ("test", yte)):
        ec.check_labels(list(ys), CLASSES) if len(ys) else None
    dist = lambda ys: {str(c): int((ys == c).sum()) for c in CLASSES}
    record = {"protocol": "tools/dataset/eval_occupancy.py", "date": time.strftime("%Y-%m-%d"), "dataset": dict(DATASET, file=os.path.basename(a.data), sha256=dsha, rows=int(len(d))),
              "input": {"channels": CH, "window_rows": WIN, "seconds_per_row": 30, "layout": "(N, 4, 32, 1), channels first, raw sensor values"},
              "label": "Room_Occupancy_Count at the newest row of the window; classes 0 to 3 people",
              "split": {"method": how, "rule": ("contiguous 96-row blocks, 70/15/15 stratified by the block's largest count, seed 1; test blocks share room and days with training"
                                              if how == "block" else f"whole days held out; test days {a.test_days}; validation days {a.val_days or 'none'}; no test window shares a day with training"),
                        "groups": {k: len(v) for k, v in groups.items()}, "test_groups": groups["test"], "frozen_before_training": how == "day"},
              "windows": {"train": int(len(ytr)), "val": int(len(yva)), "test": int(len(yte))},
              "class_distribution": {"train": dist(ytr), "val": dist(yva), "test": dist(yte)},
              "limits": ["one room: no split here measures another room", "the January test day is one day; its per-class counts are small, read the recalls with that in mind"]}
    if a.write_npz:
        np.savez_compressed(a.write_npz, train_x=Xtr, train_y=ytr, val_x=Xva, val_y=yva, test_x=Xte, test_y=yte)
        json.dump({"channels": CH, "window": WIN, "split": how, "test_days": a.test_days, "val_days": a.val_days, "data_sha256": dsha}, open(a.write_npz + ".json", "w"), indent=1)
        record["npz"] = {"path": a.write_npz, "sha256": sha(a.write_npz)}
        print(f"wrote {a.write_npz}: train {len(ytr)} val {len(yva)} test {len(yte)} windows")
    if a.model:
        preds, shape = evaluate(a.model, Xte)
        m = ec.metrics([int(v) for v in yte], preds, CLASSES)
        record["model"] = {"path": a.model, "sha256": sha(a.model), "input_shape": [int(x) if isinstance(x, int) else str(x) for x in shape]}
        if a.trained_on:
            record["model"]["trained_on"] = {"path": a.trained_on, "sha256": sha(a.trained_on)}
        if how == "block":
            record["model"]["warning"] = "the published models were trained on this same block split: this reproduces their figure, it is not a new held-out test"
        record["metrics"] = m
        print(f"{a.split} split, {m['n']} test windows: accuracy {100 * m['accuracy']:.1f}%, balanced {100 * m['balanced_accuracy']:.1f}%, recall " + ", ".join(f"{c}: {100 * r:.0f}%" for c, r in m["recall"].items()))
    if a.out:
        json.dump(record, open(a.out, "w"), indent=1)
        print(f"record written to {a.out}")


if __name__ == "__main__":
    main()
