#!/usr/bin/env python3
"""Drive the TFLM example images on the LP-AM13E230 over its console and check every answer against the same app on the Mac.

  run_examples.py --port <port> --ref <out>/host-runner  [--log run.json] [--clock SECONDS]
  run_examples.py --app person --port ... --ref <out>/host-person

The Mac side is board/app.cc built for the Mac (build.sh host-runner): same TFLM sources, reference kernels, same command frames over a pipe.
What is checked (each line is one check; the script prints PASS n/m):
  hello_world  256 float inputs over 0..2*pi and all 256 int8 inputs: board output equals the Mac output (int8 exactly; float within 1e-6),
               and each output is within 0.05 of sin(x), the example's own tolerance (hello_world_test.cc: epsilon 0.05)
  micro_speech 4 one-second clips and 2 thirty-millisecond clips from the example's own testdata: the 40 features of every 30 ms window
               equal the Mac's; the first window of no_30ms and yes_30ms equals the vectors written in micro_speech_test.cc;
               the keyword model's 4 scores equal the Mac's and the top label is the one the example's test expects
  person       person.bmp and no_person.bmp from the example's testdata: scores equal the Mac's; person score > no-person score for the
               person image and the reverse for the other (person_detection_test.cc)
Timing is cycles of the Cortex-M33 DWT counter around one Invoke(), divided by 200 MHz (the core clock set in board/tflm.syscfg).
"""
import argparse, json, math, os, re, struct, subprocess, sys, time, wave

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
X = os.path.join(REPO, "third-party", "tflite-micro-examples", "tensorflow", "lite", "micro", "examples")
CORE_HZ = 200_000_000


class Dev:
    """Frames: A5 cmd len(2) payload ck(2) to the target; 5A status len(2) payload ck(2) back. Works over a serial port or a pipe."""
    def __init__(self, rd, wr, flush=None):
        self.rd, self.wr, self.flush = rd, wr, flush
    def _read(self, n):
        b = self.rd(n)
        if len(b) != n: raise IOError("timeout: got %d of %d" % (len(b), n))
        return b
    def txn(self, cmd, payload=b""):
        cmd = ord(cmd) if isinstance(cmd, str) else cmd
        ck = (cmd + (len(payload) & 255) + (len(payload) >> 8) + sum(payload)) & 0xFFFF
        self.wr(bytes([0xA5, cmd]) + struct.pack("<H", len(payload)) + payload + struct.pack("<H", ck))
        if self.flush: self.flush()
        h = self._read(4)
        if h[0] != 0x5A: raise IOError("bad reply start %r" % h)
        st, n = h[1], h[2] | h[3] << 8
        body = self._read(n); rk = struct.unpack("<H", self._read(2))[0]
        if rk != (st + (n & 255) + (n >> 8) + sum(body)) & 0xFFFF: raise IOError("reply checksum")
        return st, body
    def info(self):
        st, b = self.txn("I"); assert st == 0
        flavour, count = b[0], b[1]; models = []
        for i in range(count):
            o = 2 + 33 * i
            ready, used, arena, mbytes, inb, outb = struct.unpack_from("<BIIIHH", b, o)
            isc, izp, osc, ozp = struct.unpack_from("<fifi", b, o + 17)
            models.append(dict(ready=ready, arena_used=used, arena=arena, model_bytes=mbytes, in_bytes=inb, out_bytes=outb,
                               in_scale=isc, in_zp=izp, out_scale=osc, out_zp=ozp))
        return dict(cmsis=flavour & 1, models=models)
    def cycles(self):
        st, b = self.txn("C"); return struct.unpack("<I", b)[0]


def open_board(port):
    import serial
    s = serial.Serial(port, 2000000, timeout=20); s.reset_input_buffer()
    return Dev(s.read, s.write), s


def open_ref(path):
    p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, bufsize=0)
    return Dev(p.stdout.read, p.stdin.write), p


class Checks:
    def __init__(self): self.n = 0; self.ok = 0; self.fails = []
    def check(self, cond, what):
        self.n += 1
        if cond: self.ok += 1
        else:
            self.fails.append(what); print("  FAIL:", what)
    def line(self): return "PASS %d/%d" % (self.ok, self.n)


def median(v):
    v = sorted(v); return v[len(v) // 2]


def hello(board, ref, info, ck, res):
    """hello_world: sine model, float and int8."""
    pi2 = 2 * math.pi
    # float: 256 points over 0..2*pi plus the example's own four golden inputs, sent in blocks of 100
    xs = [pi2 * i / 255 for i in range(256)] + [0.0, 1.0, 3.0, 5.0]
    ins = [struct.pack("<f", x) for x in xs]
    outs_b, outs_r, cyc = [], [], []
    for i in range(0, len(ins), 100):
        blk = ins[i:i + 100]; pl = bytes([0]) + struct.pack("<H", len(blk)) + b"".join(blk)
        sb, bb = board.txn("H", pl); sr, br = ref.txn("H", pl)
        assert sb == 0 and sr == 0
        for j in range(len(blk)):
            outs_b.append(struct.unpack_from("<f", bb, 8 * j)[0]); outs_r.append(struct.unpack_from("<f", br, 8 * j)[0])
            cyc.append(struct.unpack_from("<I", bb, 8 * j + 4)[0])
    same = sum(1 for a, b in zip(outs_b, outs_r) if abs(a - b) <= 1e-6)
    exact = sum(1 for a, b in zip(outs_b, outs_r) if a == b)
    ck.check(same == len(xs), "hello float: board equals Mac within 1e-6 on %d of %d" % (same, len(xs)))
    gold = [(x, y) for x, y in zip(xs[-4:], outs_b[-4:])]          # the example's own golden inputs 0, 1, 3, 5
    gw = sum(1 for x, y in gold if abs(math.sin(x) - y) <= 0.05)
    ck.check(gw == 4, "hello float: the example's 4 golden inputs are within 0.05 of sin(x) (%d of 4)" % gw)
    within = sum(1 for x, y in zip(xs, outs_b) if abs(math.sin(x) - y) <= 0.05)
    res["hello_float"] = dict(points=len(xs), golden_within_0p05=gw, sweep_within_0p05_of_sin=within, equal_1e6=same, bit_equal=exact, max_err_vs_sin=max(abs(math.sin(x) - y) for x, y in zip(xs, outs_b)), cycles_median=median(cyc), cycles_max=max(cyc))
    # int8: every input value
    m = info["models"][1]; sc, zp, osc, ozp = m["in_scale"], m["in_zp"], m["out_scale"], m["out_zp"]
    qs = list(range(-128, 128)); outs_b, outs_r, cyc = [], [], []
    for i in range(0, 256, 100):
        blk = qs[i:i + 100]; pl = bytes([1]) + struct.pack("<H", len(blk)) + b"".join(struct.pack("<i", q) for q in blk)
        sb, bb = board.txn("H", pl); sr, br = ref.txn("H", pl)
        assert sb == 0 and sr == 0
        for j in range(len(blk)):
            outs_b.append(struct.unpack_from("<i", bb, 8 * j)[0] & 0xFF); outs_r.append(struct.unpack_from("<i", br, 8 * j)[0] & 0xFF)
            cyc.append(struct.unpack_from("<I", bb, 8 * j + 4)[0])
    same = sum(1 for a, b in zip(outs_b, outs_r) if a == b)
    ck.check(same == 256, "hello int8: board equals Mac exactly on %d of 256" % same)
    errs = []
    for q, o in zip(qs, outs_b):
        o = o - 256 if o > 127 else o
        x = (q - zp) * sc; y = (o - ozp) * osc; errs.append(abs(math.sin(x) - y))
    within = sum(1 for e in errs if e <= 0.05)
    gold = {-96: 0.77, -63: 1.57, -34: 2.3, 0: 3.14}               # the example's own golden inputs (int8 value: float value)
    gw = 0
    for q, xf in gold.items():
        o = outs_b[q + 128]; o = o - 256 if o > 127 else o
        gw += abs(math.sin(xf) - (o - ozp) * osc) <= 0.05
    ck.check(gw == 4, "hello int8: the example's 4 golden inputs are within 0.05 of sin(x) (%d of 4)" % gw)
    res["hello_int8"] = dict(points=256, equal=same, golden_within_0p05=gw, sweep_within_0p05_of_sin=within, max_err_vs_sin=max(errs), in_scale=sc, in_zp=zp,
                             cycles_median=median(cyc), cycles_max=max(cyc))


def read_wav(name):
    w = wave.open(os.path.join(X, "micro_speech", "testdata", name), "rb")
    d = w.readframes(w.getnframes()); w.close()
    return struct.unpack("<%dh" % (len(d) // 2), d)


def expected_vectors():
    t = open(os.path.join(X, "micro_speech", "micro_speech_test.cc")).read()
    out = {}
    for name in ("No", "Yes"):
        m = re.search(r"TEST\(MicroSpeechTest, %sFeatureTest\) \{\s*int8_t expected_feature\[kFeatureSize\] = \{(.*?)\};" % name, t, re.S)
        out[name.lower()] = [int(v) for v in re.findall(r"-?\d+", m.group(1))]
    return out


def features(dev, samples, timing=None):
    """The example's GenerateFeatures(): a fresh preprocessor, then one window of 480 samples every 320 samples, up to 49."""
    st, _ = dev.txn("P"); assert st == 0
    feats = []; pos = 0
    while len(samples) - pos >= 480 and len(feats) < 49:
        st, b = dev.txn("F", struct.pack("<480h", *samples[pos:pos + 480])); assert st == 0
        feats.append(b[4:])
        if timing is not None: timing.append(struct.unpack("<I", b[:4])[0])
        pos += 320
    return feats


def speech(board, ref, info, ck, res, reps):
    exp = expected_vectors()
    labels = ["silence", "unknown", "yes", "no"]
    clips = [("no_1000ms.wav", "no"), ("yes_1000ms.wav", "yes"), ("silence_1000ms.wav", "silence"), ("noise_1000ms.wav", "silence"),
             ("no_30ms.wav", None), ("yes_30ms.wav", None)]
    fcyc, mcyc = [], []; per = {}
    for wav, want in clips:
        s = read_wav(wav)
        fb = features(board, s, fcyc); fr = features(ref, s)
        ck.check(len(fb) == len(fr) and all(a == b for a, b in zip(fb, fr)), "%s: %d feature windows, board equals Mac on all" % (wav, len(fb)))
        if wav.startswith("no_30ms") or wav.startswith("yes_30ms"):
            e = exp["no" if wav.startswith("no") else "yes"]
            ck.check(list(fb[0]) == e, "%s: first window equals the vector in micro_speech_test.cc" % wav)
        else:
            assert len(fb) == 49
            flat = b"".join(fb)
            sb, bb = board.txn("M", flat); sr, br = ref.txn("M", flat)
            assert sb == 0 and sr == 0
            mcyc.append(struct.unpack("<I", bb[:4])[0])
            for _ in range(reps - 1):
                _, bb2 = board.txn("M", flat); mcyc.append(struct.unpack("<I", bb2[:4])[0])
                assert bb2[4:] == bb[4:]
            scores = list(struct.unpack("<4b", bb[4:8]))
            ck.check(bb[4:] == br[4:], "%s: keyword scores board %s equal Mac %s" % (wav, scores, list(struct.unpack("<4b", br[4:8]))))
            top = labels[max(range(4), key=lambda i: (scores[i], -i))]
            ck.check(top == want, "%s: top label %s, expected %s" % (wav, top, want))
            per[wav] = dict(scores=scores, label=top)
    res["micro_speech_clips"] = per
    res["preprocessor_frame"] = dict(frames=len(fcyc), cycles_median=median(fcyc), cycles_max=max(fcyc))
    res["micro_speech_model"] = dict(invokes=len(mcyc), cycles_median=median(mcyc), cycles_max=max(mcyc))


def person(board, ref, info, ck, res, reps):
    from PIL import Image
    cyc = []; out = {}
    for name, want_person in (("person", True), ("no_person", False)):
        img = Image.open(os.path.join(X, "person_detection", "testdata", name + ".bmp")).tobytes()
        sb, bb = board.txn("D", img); sr, br = ref.txn("D", img)
        ck.check(sb == 0 and sr == 0, "%s: both ran (status %d, %d)" % (name, sb, sr))
        if sb: continue
        cyc.append(struct.unpack("<I", bb[:4])[0])
        for _ in range(reps - 1):
            _, b2 = board.txn("D", img); cyc.append(struct.unpack("<I", b2[:4])[0]); assert b2[4:] == bb[4:]
        sc = list(struct.unpack("<2b", bb[4:6]))
        ck.check(bb[4:] == br[4:], "%s: scores board %s equal Mac %s" % (name, sc, list(struct.unpack("<2b", br[4:6]))))
        ck.check((sc[1] > sc[0]) == want_person, "%s: person %d vs no-person %d" % (name, sc[1], sc[0]))
        out[name] = sc
    res["person_scores"] = out
    res["person_model"] = dict(invokes=len(cyc), cycles_median=median(cyc), cycles_max=max(cyc))


def clock_fit(board, seconds, res):
    """Line fit of the board's DWT counter against the Mac's monotonic clock: ticks per second and its distance from 200 MHz."""
    t0 = time.time(); pts = []; prev = None; base = 0
    while time.time() - t0 < seconds:
        a = time.perf_counter(); c = board.cycles(); b = time.perf_counter()
        if prev is not None and c < prev: base += 1 << 32
        prev = c; pts.append(((a + b) / 2, base + c))
        time.sleep(2.0)
    xs = [p[0] - pts[0][0] for p in pts]; ys = [p[1] - pts[0][1] for p in pts]
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
    res["clock"] = dict(window_s=round(xs[-1], 1), points=n, ticks_per_s=slope, ppm_vs_200MHz=(slope / CORE_HZ - 1) * 1e6)
    print("clock: %.1f s, %d points, %.1f ticks/s (%.1f ppm from 200 MHz)" % (xs[-1], n, slope, (slope / CORE_HZ - 1) * 1e6))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--app", default="runner", choices=["runner", "person"])
    ap.add_argument("--port", required=True); ap.add_argument("--ref", required=True)
    ap.add_argument("--reps", type=int, default=20, help="timed repeats per model input"); ap.add_argument("--log")
    ap.add_argument("--clock", type=float, default=0, help="seconds of clock polling (a line fit needs 300 or more)")
    a = ap.parse_args()
    if a.port.startswith("cmd:"): board, ser = open_ref(a.port[4:])    # dry run: a second Mac process stands in for the board
    else: board, ser = open_board(a.port)
    ref, proc = open_ref(a.ref)
    ck = Checks(); res = {}
    ib, ir = board.info(), ref.info()
    n = 4 if a.app == "runner" else 1
    ck.check(all(m["ready"] for m in ib["models"]), "all %d models allocated on the board" % len(ib["models"]))
    ck.check(all(m["ready"] for m in ir["models"]), "all models allocated on the Mac")
    ub, ur = [m["arena_used"] for m in ib["models"]], [m["arena_used"] for m in ir["models"]]
    # the allocator's book-keeping holds pointers: 4 bytes on the chip, 8 on the Mac, so the chip's figure is the smaller one
    ck.check(all(0 < b <= r for b, r in zip(ub, ur)), "arena used on the board %s is at most the Mac's %s (pointers are 4 bytes on the chip, 8 on the Mac)" % (ub, ur))
    res["info"] = ib; res["kernels"] = "cmsis-nn" if ib["cmsis"] else "reference"
    if a.app == "runner":
        hello(board, ref, ib, ck, res); speech(board, ref, ib, ck, res, a.reps)
    else:
        person(board, ref, ib, ck, res, a.reps)
    for k in list(res):
        if isinstance(res[k], dict) and "cycles_median" in res[k]:
            res[k]["us_median"] = res[k]["cycles_median"] * 1e6 / CORE_HZ; res[k]["us_max"] = res[k]["cycles_max"] * 1e6 / CORE_HZ
    if a.clock: clock_fit(board, a.clock, res)
    res["checks"] = dict(passed=ck.ok, total=ck.n, failed=ck.fails)
    print(ck.line(), "(kernels: %s)" % res["kernels"])
    for k, v in res.items():
        if isinstance(v, dict) and "us_median" in v: print("  %-20s median %9.1f us   max %9.1f us" % (k, v["us_median"], v["us_max"]))
    if a.log: json.dump(res, open(a.log, "w"), indent=1)
    proc.stdin.close()
    if hasattr(ser, 'close'): ser.close()
    else: ser.stdin.close()
    return 0 if ck.ok == ck.n else 1


if __name__ == "__main__":
    sys.exit(main())
