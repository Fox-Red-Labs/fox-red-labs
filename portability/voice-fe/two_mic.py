#!/usr/bin/env python3
"""Host measurement of the two microphone front end composed for the LP-MSPM33C321A. Needs the MSPM33 SDK and a C compiler.
  python3 -B portability/voice-fe/two_mic.py
Makes two channel files from geometry (plane waves on two microphones, plus independent noise), runs the composed
applications on this computer in virtual time and prints the change of each source in dB against what one microphone gets.
The expected figures are computed here from the geometry alone, not from the component's code: two microphones averaged
after steering have the gain |cos(pi f d (sin a - sin s) / c)| for a tone from angle a, and 1/sqrt(2) for noise that is
independent between them. This is a model of the microphones too: equal gain and phase, no room, no enclosure."""
import math
import os
import random
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "registry"))
import app_compose as C  # noqa: E402

BOARD, RATE, SOUND = "mspm33c321a", 16000, 343.0
SPACING_MM, STEER, OTHER = 60, 30, -60    # degrees from broadside, positive towards the channel 1 microphone
TONES = (500, 1000, 2500)
IN, BF, AEC, NS = "onchip-i2s-in", "audio-beamformer", "audio-aec", "audio-ns"
SRC, SINK, OUT = "audio-test-source", "audio-sink", "onchip-i2s-out"
BEAM = [IN, BF, SINK]
BEAM_SETS = [f"{IN}.channels=2", f"{BF}.mic_spacing_mm={SPACING_MM}", f"{BF}.steer_deg={STEER}",
             f"{BF}.in={IN}.out", f"{SINK}.in={BF}.out"]
FULL = ["onchip-clock", IN, SRC, BF, AEC, NS, SINK, OUT]
FULL_SETS = ["onchip-clock.mclk_hz=160000000", *BEAM_SETS[:4], f"{AEC}.in={BF}.out", f"{AEC}.ref={SRC}.ref",
             f"{NS}.in={AEC}.out", f"{SINK}.in={NS}.out", f"{OUT}.in={SRC}.ref"]
ONE_MIC = ["onchip-clock", IN, SRC, AEC, NS, SINK, OUT]    # the same chain without the beamformer, channel 0 only
ONE_SETS = ["onchip-clock.mclk_hz=160000000", f"{AEC}.in={IN}.out", f"{AEC}.ref={SRC}.ref",
            f"{NS}.in={AEC}.out", f"{SINK}.in={NS}.out", f"{OUT}.in={SRC}.ref"]


def expected_tone_db(hz, angle, steer=STEER, spacing_mm=SPACING_MM):
    turn = math.pi * hz * spacing_mm / 1000 * (math.sin(math.radians(angle)) - math.sin(math.radians(steer))) / SOUND
    return 20 * math.log10(abs(math.cos(turn)))


EXPECTED_NOISE_DB = 10 * math.log10(0.5)


def arrival(hz, angle, amp, n):
    """A plane wave at the two microphones: channel 1 hears it d sin(angle) / c seconds before channel 0."""
    lead = SPACING_MM / 1000 * math.sin(math.radians(angle)) / SOUND
    return [[amp * math.sin(2 * math.pi * hz * (i / RATE + c * lead)) for i in range(n)] for c in (0, 1)]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x))


def amplitude(x, hz):
    re = sum(v * math.cos(2 * math.pi * hz * i / RATE) for i, v in enumerate(x))
    im = sum(v * math.sin(2 * math.pi * hz * i / RATE) for i, v in enumerate(x))
    return 2 * math.hypot(re, im) / len(x)


def pcm(x):
    return struct.pack(f"<{len(x)}h", *(max(-32768, min(32767, int(round(v)))) for v in x))


def stereo(a, b):
    return [v for pair in zip(a, b) for v in pair]


def run(asks, sets, files, ms):
    """The sink's samples of one host run; files: {environment variable: samples}."""
    with tempfile.TemporaryDirectory() as t:
        env = {k: str(Path(t) / k) for k in [*files, "FRL_AUDIO_OUT"]}
        for k, v in files.items():
            Path(env[k]).write_bytes(pcm(v))
        C.compose(Path(t) / "p", BOARD, asks, sets)
        old = dict(os.environ)
        os.environ.update(env)
        try:
            out = "\n".join(C.hostrun(Path(t) / "p", ms)["output"])
        finally:
            os.environ.clear()
            os.environ.update(old)
        if " lost=0" not in out:
            raise RuntimeError("blocks were lost: " + out[-400:])
        d = Path(env["FRL_AUDIO_OUT"]).read_bytes()
    return list(struct.unpack(f"<{len(d) // 2}h", d))


def beam_only():
    """[(what, expected dB, measured dB)] for the beamformer alone."""
    n, amp, rows = 2 * RATE, 4000, []
    second = lambda x: x[RATE // 2:RATE * 3 // 2]    # one second: every tone is a whole number of cycles
    for label, angle in (("wanted", STEER), ("unwanted", OTHER)):
        mics = [[sum(v) for v in zip(*(arrival(f, angle, amp, n)[c] for f in TONES))] for c in (0, 1)]
        out = run(BEAM, BEAM_SETS, {"FRL_I2S_IN": stereo(*mics)}, 2020)
        rows += [(f"{label} {f} Hz from {angle} deg", expected_tone_db(f, angle),
                  20 * math.log10(amplitude(second(out), f) / amp)) for f in TONES]
    rnd = random.Random(3)
    mics = [[rnd.gauss(0, 1000) for _ in range(n)] for _ in (0, 1)]
    out = run(BEAM, BEAM_SETS, {"FRL_I2S_IN": stereo(*mics)}, 2020)
    low = [second(out), second(mics[0])]
    rows.append(("independent noise", EXPECTED_NOISE_DB, 20 * math.log10(rms(low[0]) / rms(low[1]))))
    return rows


def full_chain(seconds=12, measure_from=6):
    """{what: (with the beamformer dB, one microphone dB)}. Each second: wanted burst, gap, unwanted burst, gap. The echo of
    the playback (half level, 20 ms) and independent noise are always there."""
    n, amp, rnd = seconds * RATE, 6000, random.Random(4)
    ref = [int(rnd.gauss(0, 2000)) for _ in range(n)]
    echo = [[0.5 * ref[i - d] if i >= d else 0 for i in range(n)] for d in (320, 321)]
    noise = [[rnd.gauss(0, 100) for _ in range(n)] for _ in (0, 1)]
    result = {}
    for hz_w, hz_u in ((1000, 2500), (500, 1000)):
        w, u = arrival(hz_w, STEER, amp, n), arrival(hz_u, OTHER, amp, n)
        at = lambda i, start: start <= (i % RATE) / RATE < start + 0.3
        mics = [[echo[c][i] + noise[c][i] + (w[c][i] if at(i, 0.0) else 0) + (u[c][i] if at(i, 0.5) else 0) for i in range(n)]
                for c in (0, 1)]
        outs = [run(FULL, FULL_SETS, {"FRL_I2S_IN": stereo(*mics), "FRL_AUDIO_REF": ref}, seconds * 1000 + 40),
                run(ONE_MIC, ONE_SETS, {"FRL_I2S_IN": mics[0], "FRL_AUDIO_REF": ref}, seconds * 1000 + 40)]

        def cut(x, a, b):
            return [[v for v in x[s * RATE + int(a * RATE):s * RATE + int(b * RATE)]] for s in range(measure_from, seconds - 1)]

        for name, hz, a in ((f"wanted {hz_w} Hz", hz_w, 0.1), (f"unwanted {hz_u} Hz", hz_u, 0.6)):
            result[name] = tuple(20 * math.log10(sum(amplitude(s, hz) for s in cut(o, a, a + 0.18)) / (seconds - 1 - measure_from) / amp)
                                 for o in outs)
        gap = lambda x: rms([v for a in (0.38, 0.88) for s in cut(x, a, a + 0.1) for v in s])
        result[f"echo and noise between bursts ({hz_w}/{hz_u} Hz run)"] = tuple(20 * math.log10(max(gap(o), 0.5) / gap(mics[0])) for o in outs)
    return result


def main():
    print(f"microphones {SPACING_MM} mm apart, steered to {STEER} deg, unwanted source at {OTHER} deg, {RATE} Hz")
    print("beamformer alone: change against one microphone, dB (expected from geometry, measured)")
    for what, want, got in beam_only():
        print(f"  {what:34s} {want:7.2f} {got:7.2f}")
    print("whole chain (beamformer, echo canceller, noise suppression): dB against one microphone's input (chain, same chain without beamformer)")
    for what, (two, one) in full_chain().items():
        print(f"  {what:52s} {two:7.1f} {one:7.1f}")


if __name__ == "__main__":
    main()
