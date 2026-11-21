"""Train an openWakeWord "hey sparky" classifier from synthetic clips, on a Mac (CPU).
Positives/negatives: clips already generated for the microWakeWord Hey Sparky model (Piper-sample-generator
LibriTTS voices, several speakers, plus macOS `say` voices that are NOT the test voices).
Features: openWakeWord's own melspectrogram + embedding models (onnx). Classifier: 3-layer dense net on the
last 16 embedding frames (1.28 s), as in openWakeWord's trainer. Exported to TFLite (what wyoming-openwakeword loads).
Usage: python train_hey_sparky.py <mww-train dir> <out dir>"""
import sys, glob, random, os, time
import numpy as np, soundfile as sf, scipy.signal as ss
from openwakeword.utils import AudioFeatures
W, OUT = sys.argv[1], sys.argv[2]; os.makedirs(OUT, exist_ok=True)
random.seed(1); np.random.seed(1)
SR, WIN = 16000, 32000           # 2.0 s windows
F = AudioFeatures(inference_framework="onnx")
def rd(p):
    x, sr = sf.read(p, dtype="float32"); assert sr == SR
    return x if x.ndim == 1 else x[:, 0]
def pick(pat, n): L = sorted(glob.glob(pat)); random.shuffle(L); return L[:n]
bg = [rd(p) for p in glob.glob(f"{W}/audioset_16k/*.wav")] + [rd(p) for p in glob.glob(f"{W}/fma_16k/*.wav")]
rirs = [rd(p) for p in glob.glob(f"{W}/mit_rirs/*.wav")]
print("bg", len(bg), "rirs", len(rirs), flush=True)
def noise(n):
    b = random.choice(bg)
    if len(b) <= n: b = np.tile(b, n // len(b) + 2)
    s = random.randrange(len(b) - n); return b[s:s+n]
def rms(x): return np.sqrt(np.mean(x**2) + 1e-9)
def make(clip, word_end_from_end):
    x = np.zeros(WIN, np.float32)
    clip = clip[:WIN - 1600]
    e = WIN - int(word_end_from_end * SR); s = max(0, e - len(clip)); x[s:e] = clip[len(clip) - (e - s):]
    if random.random() < .5 and rirs:
        r = random.choice(rirs); r = r[:8000] if len(r) > 8000 else r
        y = ss.fftconvolve(x, r)[:WIN]; x = y * (rms(x) / rms(y))
    x *= random.uniform(.3, 1.0) / max(np.abs(x).max(), 1e-3)
    if random.random() < .85:
        n = noise(WIN); snr = random.uniform(0, 25); n = n * (rms(x) / rms(n)) / (10 ** (snr / 20)); x = x + n
    x = x / max(1.0, np.abs(x).max() / .98)
    return (x * 32767).astype(np.int16)
def feats(arr, label):
    out = []
    for i in range(0, len(arr), 256):
        e = F.embed_clips(np.stack(arr[i:i+256]), batch_size=64); out.append(e[:, -16:, :])
    return np.concatenate(out).astype(np.float32)
NP, NN = int(os.environ.get("NP", 9000)), int(os.environ.get("NN", 9000))
pos = pick(f"{W}/pos_all/*.wav", NP * 2 // 3) + pick(f"{W}/pos_r3/*.wav", NP // 3)
neg = pick(f"{W}/neg_all/*.wav", NN * 2 // 3) + pick(f"{W}/neg_r3/*.wav", NN // 3)
t = time.time()
cache = f"{OUT}/feats_cache.npz"
if os.path.exists(cache):
    z = np.load(cache); Xp, Xn, Xb = z["Xp"], z["Xn"], z["Xb"]
else:
    Xp = feats([make(rd(p), random.uniform(.05, .4)) for p in pos], 1); print("pos", Xp.shape, time.time() - t, flush=True)
    Xn = feats([make(rd(p), random.uniform(.0, 1.2)) for p in neg], 0); print("neg speech", Xn.shape, time.time() - t, flush=True)
    # background-only windows
    Xb = feats([ (np.clip(noise(WIN) * random.uniform(.1, 1.), -1, 1) * 32767).astype(np.int16) for _ in range(4000)], 0)
    np.savez(cache, Xp=Xp, Xn=Xn, Xb=Xb)
print("bg", Xb.shape, flush=True)
acav = np.load(f"{OUT}/../acav.npy", mmap_mode="r"); print("acav", acav.shape, acav.dtype, flush=True)
vf = np.load(f"{OUT}/../val_feats.npy"); print("val frames", vf.shape, flush=True)
from numpy.lib.stride_tricks import sliding_window_view
val = sliding_window_view(vf, (16, 96))[:, 0].astype(np.float32)   # one window per 80 ms frame, about 10.7 h of speech and noise
import tensorflow as tf
tf.keras.utils.set_random_seed(1)
def build(u=128):
    i = tf.keras.Input((16, 96)); x = tf.keras.layers.Flatten()(i)
    for _ in range(2):
        x = tf.keras.layers.Dense(u)(x); x = tf.keras.layers.LayerNormalization()(x); x = tf.keras.layers.ReLU()(x); x = tf.keras.layers.Dropout(.1)(x)
    return tf.keras.Model(i, tf.keras.layers.Dense(1, activation="sigmoid")(x))
perm = np.random.permutation(len(Xp)); k = int(.9 * len(perm)); ptr, pva = Xp[perm[:k]], Xp[perm[k:]]
rng = np.random.default_rng(1)
sub = np.sort(rng.choice(len(acav), 800000, replace=False)); Xa = np.asarray(acav[sub]).astype(np.float32)
hard = np.zeros((0, 16, 96), np.float32)
def score_acav(m, chunk=200000):
    out = []
    for a in range(0, len(acav), chunk): out.append(m.predict(np.asarray(acav[a:a+chunk]).astype(np.float32), batch_size=16384, verbose=0)[:, 0])
    return np.concatenate(out)
m = build(); m.compile(tf.keras.optimizers.Adam(1e-3), "binary_crossentropy")
for rnd in range(5):
    X = np.concatenate([ptr, Xn, Xb, Xa, hard]); y = np.concatenate([np.ones(len(ptr)), np.zeros(len(X) - len(ptr))]).astype(np.float32)
    w = np.concatenate([np.full(len(ptr), 4.0), np.full(len(Xn), 3.0), np.full(len(Xb), 1.0), np.full(len(Xa), 1.0), np.full(len(hard), 6.0)]).astype(np.float32)
    m.optimizer.learning_rate = 1e-3 * (.6 ** rnd)
    m.fit(X, y, sample_weight=w, batch_size=1024, epochs=8, verbose=0, shuffle=True)
    sv = m.predict(val, batch_size=16384, verbose=0)[:, 0]; sp = m.predict(pva, verbose=0)[:, 0]; hours = len(val) * 0.08 / 3600
    # events: a run of consecutive windows above the threshold counts once
    def ev(t): a = (sv > t).astype(np.int8); return int(np.sum(np.diff(a, prepend=0) == 1)) / hours
    print(f"round {rnd}: train windows {len(X)} (hard {len(hard)}); val ~{hours:.1f} h; " + "; ".join(f"thr {t}: recall {np.mean(sp>t):.3f}, false events/h {ev(t):.2f}" for t in (.5, .7, .9)), flush=True)
    sa = score_acav(m); idx = np.where(sa > .3)[0]; idx = idx[:300000]
    hard = np.concatenate([hard, np.asarray(acav[np.sort(idx)]).astype(np.float32)])[-300000:]
    print(f"  mined {len(idx)} hard windows from {len(acav)}", flush=True)
conv = tf.lite.TFLiteConverter.from_keras_model(m); open(f"{OUT}/hey_sparky.tflite", "wb").write(conv.convert())
np.save(f"{OUT}/val_scores.npy", sv)
print("saved", flush=True)
