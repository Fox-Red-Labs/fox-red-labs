#!/usr/bin/env python3
"""prep_kws_ic.py <kws_test_set_v0.02.tar.gz> <cifar-10-python.tar.gz> <kws_int8.tflite> <out dir>
Builds the int8 test inputs and labels for keyword spotting and image classification.
KWS: the 4,890 clips of the speech-commands v0.02 test set, features computed the way third-party/mlperf-tiny/kws/get_dataset.py does
(clip divided by its maximum, STFT 480/320 with a Hann window, 40 mel bins 20 to 4000 Hz, log, DCT, first 10 coefficients, 49 x 10),
then x / input scale + zero point cast to int8, as kws/make_bin_files.py does. Needs TensorFlow (host only).
IC: the 10,000 CIFAR-10 test images, uint8 minus 128 (the model's input scale is 1.0, zero point -128)."""
import sys, os, tarfile, pickle, numpy as np, tensorflow as tf
kws_tar, cif_tar, tfl, out = sys.argv[1:5]
os.makedirs(out, exist_ok=True)
words = ["Down", "Go", "Left", "No", "Off", "On", "Right", "Stop", "Up", "Yes", "Silence", "Unknown"]
folder = {"down": 0, "go": 1, "left": 2, "no": 3, "off": 4, "on": 5, "right": 6, "stop": 7, "up": 8, "yes": 9, "_silence_": 10, "_unknown_": 11}
it = tf.lite.Interpreter(model_path=tfl, experimental_op_resolver_type=tf.lite.experimental.OpResolverType.BUILTIN_WITHOUT_DEFAULT_DELEGATES)
it.allocate_tensors(); s, z = it.get_input_details()[0]["quantization"]
lin2mel = tf.signal.linear_to_mel_weight_matrix(40, 257, 16000, 20.0, 4000.0)
def feats(a16):
    w = tf.cast(a16, tf.float32); w = w / tf.reduce_max(w)
    w = tf.pad(w, [[0, 16000 - tf.shape(w)[-1]]])
    w = tf.slice(tf.pad(w, [[2, 2]]), [2], [16000])
    st = tf.signal.stft(w, frame_length=480, frame_step=320, fft_length=None, window_fn=tf.signal.hann_window)
    sp = tf.abs(st); mel = tf.tensordot(sp, lin2mel, 1)
    lm = tf.math.log(mel + 1e-6)
    return tf.signal.mfccs_from_log_mel_spectrograms(lm)[..., :10].numpy().reshape(49, 10, 1)
X, Y, names = [], [], []
with tarfile.open(kws_tar) as t:
    for m in sorted(t.getmembers(), key=lambda m: m.name):
        if not m.name.endswith(".wav"): continue
        cls = m.name.split("/")[-2]
        if cls not in folder: continue
        d = t.extractfile(m).read()
        a = np.frombuffer(d[44:], dtype=np.int16)   # 16-bit mono PCM, 44-byte header
        f = feats(a)
        q = np.array(f / s + z, dtype=np.int8)
        X.append(q.reshape(-1)); Y.append(folder[cls]); names.append(m.name)
X = np.stack(X); Y = np.array(Y)
np.savez_compressed(os.path.join(out, "kws.npz"), x=X, y=Y)
print("kws", X.shape, np.bincount(Y, minlength=12).tolist(), "scale", s, "zp", z)
with tarfile.open(cif_tar) as t:
    b = pickle.load(t.extractfile("cifar-10-batches-py/test_batch"), encoding="bytes")
img = b[b"data"].reshape(-1, 3, 32, 32).transpose(0, 2, 3, 1)   # NHWC, uint8
x = (img.astype(np.int16) - 128).astype(np.int8).reshape(len(img), -1)
np.savez_compressed(os.path.join(out, "ic.npz"), x=x, y=np.array(b[b"labels"]))
print("ic", x.shape)
