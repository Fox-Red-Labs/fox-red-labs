#!/usr/bin/env python3
"""prep_ad.py <dev_data_ToyCar.zip> <ad01_int8.tflite> <out.npz>
Anomaly detection test inputs. The files are the 247 the benchmark scores (third-party/mlperf-tiny/benchmark/evaluation/datasets/ad01/y_labels.csv),
taken from the DCASE 2020 task 2 ToyCar development test set. Each file gives 196 windows of 5 frames x 128 log-mel bins (640 values) with the
benchmark's own code (third-party/mlperf-tiny/benchmark/training/anomaly_detection/common.py: librosa mel spectrogram, 20/power*log10, frames 50 to 250).
Each float window is quantized to int8 with the model's input scale and zero point (round to nearest, clipped)."""
import sys, os, zipfile, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "../../.."))
AD = os.path.join(REPO, "third-party/mlperf-tiny/benchmark/training/anomaly_detection")
sys.path.insert(0, AD)
import common as com
from ai_edge_litert.interpreter import Interpreter
zp, tfl, out = sys.argv[1:4]
it = Interpreter(tfl); it.allocate_tensors(); s, z = it.get_input_details()[0]["quantization"]
names = [l.split(",")[0].replace("_hist_librosa.bin", "") for l in open(os.path.join(REPO, "third-party/mlperf-tiny/benchmark/evaluation/datasets/ad01/y_labels.csv")) if l.strip()]
Z = zipfile.ZipFile(zp); tmp = os.path.join(os.path.dirname(out), "ad_wav"); os.makedirs(tmp, exist_ok=True)
FX, XQ, FI, MID, LAB = [], [], [], [], []
for k, n in enumerate(names):
    p = Z.extract("ToyCar/test/%s.wav" % n, tmp)
    v = com.file_to_vector_array(p, n_mels=128, frames=5, n_fft=1024, hop_length=512, power=2.0)
    FX.append(v.astype(np.float32)); XQ.append(np.clip(np.round(v / s + z), -128, 127).astype(np.int8))
    FI += [k] * len(v); MID.append(int(n.split("_")[2])); LAB.append(0 if n.startswith("normal") else 1)
np.savez_compressed(out, xf=np.concatenate(FX), x=np.concatenate(XQ), file_idx=np.array(FI), machine_id=np.array(MID), label=np.array(LAB), names=np.array(names), scale=s, zp=z)
print("files", len(names), "windows", len(FI), "anomalous files", sum(LAB), "scale", s, "zp", z)
