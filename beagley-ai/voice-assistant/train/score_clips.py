"""Offline check of the TFLite model: max score over a clip streamed with silence (or noise) around it.
python score_clips.py <model.tflite> <audio dir> [noise]"""
import sys, glob, numpy as np, soundfile as sf
from openwakeword.utils import AudioFeatures
import tensorflow as tf
it = tf.lite.Interpreter(model_path=sys.argv[1]); it.allocate_tensors(); i0 = it.get_input_details()[0]; o0 = it.get_output_details()[0]
F = AudioFeatures(inference_framework="onnx"); rng = np.random.default_rng(0)
def score(x):
    x = np.concatenate([np.zeros(32000, np.float32), x, np.zeros(11200, np.float32)])
    x = np.concatenate([x, np.zeros(-len(x) % 16000, np.float32)])
    if len(sys.argv) > 3: x = x + rng.normal(0, 0.003, len(x)).astype(np.float32)
    a = (x * 32767).astype(np.int16); e = F.embed_clips(np.stack([a, a]), batch_size=2)[0]
    best = 0
    for s in range(0, len(e) - 15):
        it.set_tensor(i0["index"], e[s:s+16][None].astype(np.float32)); it.invoke(); best = max(best, float(it.get_tensor(o0["index"])[0, 0]))
    return best
for sub in ("pos_hey_sparky", "near_miss", "speech"):
    sc = np.array([score(sf.read(f, dtype="float32")[0]) for f in sorted(glob.glob(f"{sys.argv[2]}/{sub}/*.wav"))])
    print(sub, len(sc), "max-score quantiles 0/25/50/75/100:", np.round(np.quantile(sc, [0, .25, .5, .75, 1]), 3), " >0.5:", int((sc > .5).sum()), " >0.9:", int((sc > .9).sum()))
