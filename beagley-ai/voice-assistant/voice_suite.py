"""Voice pipeline bench, driven from the Mac against the board's three Wyoming services.
  python voice_suite.py tts   <host>              Piper: 3 sentence lengths x 3 runs through the Wyoming port
  python voice_suite.py wake  <host> <model>      openWakeWord: hits and false triggers on the clips in audio/
  python voice_suite.py load  <host> <model> <streams>   CPU of the wake word container for N real-time streams (30 s)
  python voice_suite.py asr   <host>              Whisper: every clip in audio/speech and audio/e2e
  python voice_suite.py e2e   <host> <model>      wake -> transcript -> canned answer -> Piper WAV, per-stage latency
Needs: pip install wyoming. Cgroup CPU is read over ssh from the container (ssh alias `beagley`)."""
import sys, os, glob, asyncio, time, json, statistics as st, subprocess, re
import wy
HERE = os.path.dirname(os.path.abspath(__file__)); A = os.path.join(HERE, "audio")
PIPER, OWW, WHISPER = 10200, 10400, 10300
TEXTS = [("short (5 words)", "The kitchen light is on."),
         ("medium (16 words)", "It is a quarter past three, and the living room is twenty one degrees with the heating off."),
         ("long (41 words, 2 sentences)", "The board has four Cortex A53 cores and two C7x accelerators, and the speech models run on the Arm cores. A run of this voice takes a little under a second for each second of speech, so a short answer arrives quickly.")]
def med(x): return st.median(x)

async def cmd_tts(host):
    await wy.tts(host, PIPER, "Warm up.")
    for name, text in TEXTS:
        rows = []
        for r in range(3):
            d = await wy.tts(host, PIPER, text); dur = len(d["pcm"]) / 2 / d["rate"]
            rows.append((d["t_first_audio"], d["t_done"], dur)); print(f"  {name} run{r+1}: first {d['t_first_audio']:.3f} s, done {d['t_done']:.3f} s, audio {dur:.2f} s, RTF {d['t_done']/dur:.3f}")
        print(f"{name}: median first {med(r[0] for r in rows):.3f} s, done {med(r[1] for r in rows):.3f} s, RTF {med(r[1]/r[2] for r in rows):.3f}")

async def detect_clip(host, model, path, realtime=False):
    dets, t_end, t_all = await wy.wake(host, OWW, wy.read_wav(path), [model], realtime=realtime)
    return dets

async def cmd_wake(host, model):
    """Each set is one long stream: 3 s of silence, then every clip followed by 2.5 s of silence (the server's refractory time is 2 s). A clip counts as a hit when a Detection lands between its start and 0.6 s after its end."""
    GAP = b"\0\0" * int(16000 * 2.2)
    async def run(files):
        pcm = b"\0\0" * 48000; spans = []
        for f in files:
            p = wy.read_wav(f); spans.append((len(pcm) / 32000, (len(pcm) + len(p)) / 32000)); pcm += p + GAP
        dets = await wy.wake_stream(host, OWW, pcm, [model])
        return dets, spans, len(pcm) / 32000
    for s, positive in (("pos_hey_sparky", True), ("near_miss", False)):
        files = sorted(glob.glob(f"{A}/{s}/*.wav")); dets, spans, secs = await run(files); hits = 0; used = set()
        for f, (a0, a1) in zip(files, spans):
            hit = [d for d in dets if a0 <= d[1] <= a1 + 0.6]; used.update(id(d) for d in hit); hits += bool(hit)
            print(f"  {s}/{os.path.basename(f)}: {'HIT at %.2f s into the clip' % (hit[0][1] - a0) if hit else 'no'}")
        print(f"{s}: {hits} of {len(files)} clips triggered '{model}' ({len(dets)} detections in {secs:.0f} s of audio)")
    files = sorted(glob.glob(f"{A}/speech/*.wav")); dets, spans, secs = await run(files)
    print(f"speech: {len(dets)} triggers in {secs:.0f} s ({secs/60:.1f} min) of other speech incl. gaps, {len(files)} clips", [round(d[1], 1) for d in dets])

def cpu_usec(container):
    out = subprocess.run(["ssh", "beagley", f"docker exec {container} cat /sys/fs/cgroup/cpu.stat"], capture_output=True, text=True).stdout
    return int(re.search(r"usage_usec (\d+)", out).group(1)), time.perf_counter()

async def cmd_load(host, model, streams, secs=30):
    pcm = b"".join(wy.read_wav(f) for f in sorted(glob.glob(f"{A}/speech/*.wav")))[: 16000 * 2 * secs]
    pcm = pcm + b"\0\0" * (16000 * secs - len(pcm) // 2) if len(pcm) < 32000 * secs else pcm
    async def one():
        await wy.wake(host, OWW, pcm, [model], realtime=True, lead_s=0, tail_s=0)
    u0, t0 = cpu_usec("voice-oww"); await asyncio.gather(*[one() for _ in range(streams)]); u1, t1 = cpu_usec("voice-oww")
    cores = (u1 - u0) / 1e6 / (t1 - t0)
    print(f"{streams} stream(s), {t1-t0:.1f} s wall: container CPU {cores:.3f} cores = {cores/4*100:.1f}% of the 4-core board, {cores/streams*100:.1f}% of one core per stream")

async def cmd_asr(host):
    files = sorted(glob.glob(f"{A}/speech/*.wav")) + sorted(glob.glob(f"{A}/e2e/*.wav"))
    await wy.asr(host, WHISPER, wy.read_wav(files[-1]))  # warm up: the model loads on first use
    for f in files:
        pcm = wy.read_wav(f); dur = len(pcm) / 32000
        text, t_after, t_all = await wy.asr(host, WHISPER, pcm)
        print(f"{os.path.relpath(f, A)}\t{dur:.2f}s\tafter-end {t_after:.2f}s\tRTF {t_after/dur:.2f}\t{text}")

async def cmd_lag(host, model):
    # Steady-state lag: 5 s of silence first so the per-connection model load is over, then the clip, all in real time.
    # lag = wall time the Detection event arrives minus the audio time of the chunk that triggered it.
    rows = []
    for f in sorted(glob.glob(f"{A}/pos_hey_sparky/*_180.wav"))[:10]:
        dets, _, _ = await wy.wake(host, OWW, wy.read_wav(f), [model], realtime=True, lead_s=5.0, tail_s=2.0)
        if dets:
            rows.append(dets[0][2] - dets[0][1]); print(f"  {os.path.basename(f)}: detected at audio {dets[0][1]:.2f} s, event at wall {dets[0][2]:.2f} s, lag {rows[-1]:.2f} s")
        else: print(f"  {os.path.basename(f)}: no detection")
    if rows: print(f"lag median {med(rows):.2f} s over {len(rows)} detections")

async def cmd_e2e(host, model):
    os.makedirs(f"{HERE}/out", exist_ok=True)
    CANNED = {"what time is it": "It is half past three."}
    for f in sorted(glob.glob(f"{A}/e2e/*.wav")) * 3:
        pcm = wy.read_wav(f); dur = len(pcm) / 32000; T = {}
        t0 = time.perf_counter()
        dets, t_end, _ = await wy.wake(host, OWW, pcm, [model], realtime=True, lead_s=1.0, tail_s=1.5)
        if not dets:
            print(f"{os.path.basename(f)}: NO WAKE ({dur:.2f} s of audio); stopped, as a device would"); continue
        T["wake_det_at_stream_s"] = dets[0][1] - 1.0; T["wake_event_wall_s"] = dets[0][2]
        cut = max(0, int((dets[0][1] - 1.0) * 32000)); rest = pcm[cut:]
        text, t_after, _ = await wy.asr(host, WHISPER, rest); T["asr_after_end_s"] = t_after
        low = re.sub(r"[^a-z ]", "", text.lower()).strip()
        answer = next((a for k, a in CANNED.items() if k in low), "Sorry, I do not know that one.")
        d = await wy.tts(host, PIPER, answer); T["tts_first_audio_s"] = d["t_first_audio"]; T["tts_done_s"] = d["t_done"]
        out = f"{HERE}/out/{os.path.basename(f)[:-4]}-answer.wav"; open(out, "wb").write(wy.pcm_to_wav(d["pcm"], d["rate"]))
        T["end_of_speech_to_first_answer_audio_s"] = T["asr_after_end_s"] + T["tts_first_audio_s"]
        print(json.dumps(dict(clip=os.path.basename(f), clip_s=round(dur, 2), transcript=text.strip(), answer=answer, answer_audio_s=round(len(d["pcm"]) / 2 / d["rate"], 2), **{k: round(v, 3) for k, v in T.items()})))

if __name__ == "__main__":
    c, host = sys.argv[1], sys.argv[2]
    if c == "tts": asyncio.run(cmd_tts(host))
    elif c == "wake": asyncio.run(cmd_wake(host, sys.argv[3]))
    elif c == "load": asyncio.run(cmd_load(host, sys.argv[3], int(sys.argv[4])))
    elif c == "asr": asyncio.run(cmd_asr(host))
    elif c == "lag": asyncio.run(cmd_lag(host, sys.argv[3]))
    elif c == "e2e": asyncio.run(cmd_e2e(host, sys.argv[3]))
