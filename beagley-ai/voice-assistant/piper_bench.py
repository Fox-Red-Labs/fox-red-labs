"""Piper timing inside the wyoming-piper image: load time, time to first audio chunk, real-time factor.
Run on the board:  docker exec voice-piper /usr/src/.venv/bin/python /tmp/piper_bench.py /data/en_US-lessac-medium.onnx [runs]
Piper yields one audio chunk per sentence, so time to first audio is the time to the first sentence."""
import sys, time, statistics as st, wave, io
from piper import PiperVoice
TEXTS = {
 "short (5 words)": "The kitchen light is on.",
 "medium (16 words)": "It is a quarter past three, and the living room is twenty one degrees with the heating off.",
 "long (41 words, 2 sentences)": "The board has four Cortex A53 cores and two C7x accelerators, and the speech models run on the Arm cores. A run of this voice takes a little under a second for each second of speech, so a short answer arrives quickly.",
}
model = sys.argv[1]; runs = int(sys.argv[2]) if len(sys.argv) > 2 else 3
t = time.perf_counter(); voice = PiperVoice.load(model); load_s = time.perf_counter() - t
print(f"load_s {load_s:.3f}  sample_rate {voice.config.sample_rate}")
list(voice.synthesize("Warm up."))  # first-call graph setup, not counted
for name, text in TEXTS.items():
    rows = []
    for r in range(runs):
        t0 = time.perf_counter(); first = None; n = 0
        for ch in voice.synthesize(text):
            if first is None: first = time.perf_counter() - t0
            n += len(ch.audio_int16_bytes) // 2; sr = ch.sample_rate
        total = time.perf_counter() - t0; dur = n / sr
        rows.append((first, total, dur)); print(f"  {name} run{r+1}: first {first:.3f} s, total {total:.3f} s, audio {dur:.2f} s, RTF {total/dur:.3f}")
    print(f"{name}: median first {st.median(r[0] for r in rows):.3f} s, total {st.median(r[1] for r in rows):.3f} s, audio {rows[0][2]:.2f} s, RTF {st.median(r[1]/r[2] for r in rows):.3f}")
