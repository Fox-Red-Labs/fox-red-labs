#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""make_datasets.py: build the MLPerf Tiny input files (ic01, vww01, ad01) the benchmark's way.

  make_datasets.py ic  --cifar cifar-10-python.tar.gz
  make_datasets.py vww --vww-npz vww.npz            (stand-in) or --vww-archive <the benchmark's pre-resized archive>
  make_datasets.py ad  --toycar dev_data_ToyCar.zip
  make_datasets.py kws --kws-src <datasets>/kws01   (link or copy the official kws01 files)
  make_datasets.py all ...                          (every model whose source is given)

Every command writes <out>/<model>/ with the official y_labels.csv copied in beside the .bin files and then
checks that every file the list names exists with the right byte count.

Formats (benchmark/evaluation/datasets/README.md and the training folders, mlcommons/tiny commit
4addd0fa08d216e20637637874e084895f289da4):
  ic01  3,072 bytes uint8, 32x32 interleaved RGB (train.load_cifar_10_data: rollaxis to HWC; perf_samples_loader.py
        writes the CIFAR-10 test image whose file name is in the list).
  vww01 27,648 bytes uint8, 96x96 RGB, [0] = upper left. The benchmark's own files are pre-resized in its dataset
        archive (download_and_train_vww.sh). Without that archive, --vww-npz uses an earlier lab preparation: the COCO
        image of each id squashed to 96x96 with PIL bilinear (NOT the benchmark's resize).
  ad01  float32 little-endian, log-mel of the ToyCar test wav, frames 50 to 249 of 128 mel bins, stored frame after
        frame (200 x 128 x 4 = 102,400 bytes); the runner slides a 2,560-byte window by 512 bytes (196 windows).
        Same call as common.file_to_vector_array(save_bin=True): librosa melspectrogram n_fft 1024, hop 512,
        power 2, 20/power*log10(mel + float epsilon).
"""
import argparse, os, pickle, shutil, sys, tarfile, zipfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
DEF_LABELS = os.path.join(PORT, "out-work", "eembc-energyrunner", "datasets")
DEF_OUT = os.path.join(PORT, "out-work", "datasets")
SIZES = {"ic01": 3072, "vww01": 27648, "ad01": 200 * 128 * 4}


def read_labels(path):
    rows = []
    for ln in open(path):
        ln = ln.strip()
        if ln:
            rows.append([c.strip() for c in ln.split(",")])
    return rows


def prepare(args, model):
    d = os.path.join(args.out, model)
    os.makedirs(d, exist_ok=True)
    src = os.path.join(args.labels, model, "y_labels.csv")
    shutil.copyfile(src, os.path.join(d, "y_labels.csv"))
    return d, read_labels(src)


def check(d, rows, size):
    bad = 0
    for r in rows:
        p = os.path.join(d, r[0])
        if not os.path.isfile(p) or os.path.getsize(p) != size:
            print("BAD", p, os.path.getsize(p) if os.path.isfile(p) else "missing")
            bad += 1
    if bad:
        sys.exit("%s: %d of %d files missing or the wrong size" % (d, bad, len(rows)))
    print("%s: %d files of %d bytes, y_labels.csv in place" % (d, len(rows), size))


def make_ic(args):
    d, rows = prepare(args, "ic01")
    with tarfile.open(args.cifar) as t:
        b = pickle.load(t.extractfile("cifar-10-batches-py/test_batch"), encoding="bytes")
    names = [n.decode()[:-3] + "bin" for n in b[b"filenames"]]
    data = np.rollaxis(np.asarray(b[b"data"]).reshape(-1, 3, 32, 32), 1, 4)   # train.py: HWC, uint8
    labels = b[b"labels"]
    for r in rows:
        hits = [i for i, n in enumerate(names) if n == r[0]]
        if len(hits) != 1:
            sys.exit("%s: %d CIFAR-10 test images carry this name" % (r[0], len(hits)))
        i = hits[0]
        if int(r[2]) != labels[i]:
            sys.exit("%s: list says class %s, CIFAR-10 says %d" % (r[0], r[2], labels[i]))
        open(os.path.join(d, r[0]), "wb").write(np.ascontiguousarray(data[i], dtype=np.uint8).tobytes())
    check(d, rows, SIZES["ic01"])


def make_vww(args):
    d, rows = prepare(args, "vww01")
    if args.vww_archive:
        import tarfile as tf
        want = {r[0] for r in rows}
        got = 0
        with tf.open(args.vww_archive) as t:
            for m in t:
                n = os.path.basename(m.name)
                if m.isfile() and n in want:
                    open(os.path.join(d, n), "wb").write(t.extractfile(m).read()); got += 1
        print("benchmark archive: %d files copied" % got)
    else:
        z = np.load(args.vww_npz)
        x, y = z["x"], z["y"]
        if len(x) != len(rows) or [int(r[2]) for r in rows] != y.tolist():
            sys.exit("vww npz does not match the label list (count or order)")
        for r, im in zip(rows, x):
            open(os.path.join(d, r[0]), "wb").write((im.astype(np.int16) + 128).astype(np.uint8).tobytes())
        print("STAND-IN: 1,000 COCO images squashed to 96x96 with PIL bilinear, not the benchmark's resize")
    check(d, rows, SIZES["vww01"])


def make_ad(args):
    import librosa
    d, rows = prepare(args, "ad01")
    z = zipfile.ZipFile(args.toycar)
    tmp = os.path.join(args.out, "_ad_wav")
    os.makedirs(tmp, exist_ok=True)
    for k, r in enumerate(rows):
        stem = r[0].replace("_hist_librosa.bin", "")
        p = z.extract("ToyCar/test/%s.wav" % stem, tmp)
        y, sr = librosa.load(p, sr=None, mono=False)
        mel = librosa.feature.melspectrogram(y=y, sr=sr, n_fft=1024, hop_length=512, n_mels=128, power=2.0)
        lm = 20.0 / 2.0 * np.log10(mel + sys.float_info.epsilon)[:, 50:250]
        np.swapaxes(lm, 0, 1).astype("<f4").tofile(os.path.join(d, r[0]))
        os.remove(p)
        if k % 40 == 0:
            print("ad01 %d/%d" % (k, len(rows)), flush=True)
    shutil.rmtree(tmp, ignore_errors=True)
    check(d, rows, SIZES["ad01"])


def make_kws(args):
    dst = os.path.join(args.out, "kws01")
    src = os.path.abspath(args.kws_src or os.path.join(args.labels, "kws01"))
    if os.path.lexists(dst):
        os.remove(dst) if os.path.islink(dst) else shutil.rmtree(dst)
    os.makedirs(args.out, exist_ok=True)
    os.symlink(src, dst)
    rows = read_labels(os.path.join(dst, "y_labels.csv"))
    check(dst, rows, 490)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["ic", "vww", "ad", "kws", "all"])
    ap.add_argument("--out", default=DEF_OUT)
    ap.add_argument("--labels", default=DEF_LABELS, help="folder holding the official ic01 vww01 ad01 kws01 folders")
    ap.add_argument("--cifar")
    ap.add_argument("--vww-npz")
    ap.add_argument("--vww-archive")
    ap.add_argument("--toycar")
    ap.add_argument("--kws-src")
    a = ap.parse_args()
    todo = {"ic": [("cifar", make_ic)], "vww": [("vww_npz", make_vww)], "ad": [("toycar", make_ad)], "kws": [(None, make_kws)]}
    if a.cmd == "all":
        steps = [("cifar", make_ic), ("vww_npz", make_vww), ("toycar", make_ad), (None, make_kws)]
    else:
        steps = todo[a.cmd]
    for need, fn in steps:
        if need == "vww_npz" and a.vww_archive:
            fn(a); continue
        if need and not getattr(a, need):
            if a.cmd == "all":
                print("skipped %s: --%s not given" % (fn.__name__, need.replace("_", "-"))); continue
            sys.exit("--%s is required" % need.replace("_", "-"))
        fn(a)


if __name__ == "__main__":
    main()
