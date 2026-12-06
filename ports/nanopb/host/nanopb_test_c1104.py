#!/usr/bin/env python3
"""LP-MSPM0C1104 variant of nanopb_test.py: limits of the trimmed build (text 8 bytes, 4 samples, receive buffer 52 bytes, no temperature read).
Drive the nanopb command server on the board over its serial port with Google's protobuf library.
Classes come from protoc (grpcio-tools) run on the same proto/sensor.proto the board's C was generated from.
  python3 nanopb_test.py --port /dev/cu.usbmodem<serial>1 [--baud 921600] [--seed N] [--valid 1000] [--bad 200] [--proto proto/sensor.proto]
Run it from a Python virtual environment with: protobuf grpcio-tools pyserial. Ends 'NANOPB CHECK: PASS' or 'FAIL'."""
import argparse, os, random, statistics, subprocess, sys, tempfile, time, json, importlib.util
import serial

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True)
ap.add_argument("--baud", type=int, default=921600)
ap.add_argument("--seed", type=int, default=1)
ap.add_argument("--valid", type=int, default=1000)
ap.add_argument("--bad", type=int, default=200)
ap.add_argument("--proto", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "proto-c1104", "sensor.proto"))
ap.add_argument("--json", help="write the run's numbers here")
a = ap.parse_args()

# protoc via grpcio-tools, into a throwaway folder
tmp = tempfile.mkdtemp(prefix="pb2-")
pd = os.path.dirname(os.path.abspath(a.proto))
r = subprocess.run([sys.executable, "-m", "grpc_tools.protoc", f"-I{pd}", f"--python_out={tmp}", os.path.basename(a.proto)], capture_output=True, text=True)
if r.returncode: sys.exit("protoc failed: " + r.stderr)
spec = importlib.util.spec_from_file_location("sensor_pb2", os.path.join(tmp, "sensor_pb2.py"))
pb = importlib.util.module_from_spec(spec); spec.loader.exec_module(pb)
import google.protobuf; PBVER = google.protobuf.__version__

rng = random.Random(a.seed)
ser = serial.Serial(a.port, a.baud, timeout=1.0)
ser.reset_input_buffer()
RX_MAX = 52; MAXT = 8; MAXS = 4
ok_n = fail_n = 0
fails = []
def check(cond, what):
    global ok_n, fail_n
    if cond: ok_n += 1
    else:
        fail_n += 1
        if len(fails) < 20: fails.append(what); print("FAIL", what)
    return cond

def exchange(frame: bytes, wait=1.0):
    """send raw bytes, return (reply bytes or None, seconds)"""
    if ser.timeout != wait: ser.timeout = wait     # never change it after the write: that call lost the request
    t0 = time.perf_counter(); ser.write(frame)
    n = ser.read(1)
    if not n: return None, time.perf_counter() - t0
    body = ser.read(n[0]) if n[0] else b""
    return (body if len(body) == n[0] else None), time.perf_counter() - t0

def send_cmd(c):
    p = c.SerializeToString(); assert len(p) <= RX_MAX, len(p)
    body, dt = exchange(bytes([len(p)]) + p)
    return p, body, dt

def rand_text(n): return "".join(rng.choice("abcdefghijklmnopqrstuvwxyz0123456789 _-") for _ in range(n))
S32 = lambda: rng.choice([0, 1, -1, rng.randint(-2**31, 2**31 - 1), rng.randint(-300, 300), 2**31 - 1, -2**31])

state = {"count": 0, "led": 0, "state": pb.STATE_IDLE}
dec_samples, enc_samples, rtts, last_ts = [], [], [], [0]
last_reply_len = [None]
stack_seen = [0]

def valid_cmd(kind=None, full=False):
    c = pb.Command(); c.seq = rng.choice([0, rng.randint(1, 2**32 - 1), rng.randint(1, 1000)])
    kind = kind or rng.choice(["led", "led", "pin", "counter", "echo", "echo", "echo", "echo", "stack"])
    if kind == "led": c.set_led.on = bool(rng.getrandbits(1)); c.set_led.SetInParent()
    elif kind == "echo":
        e = c.echo; e.SetInParent(); e.value = S32() 
        e.text = rand_text(MAXT if full else rng.randint(0, MAXT))
        k = MAXS if full else rng.randint(0, MAXS)
        e.samples.extend([rng.choice([-2**31, 2**31 - 1]) if full else S32() for _ in range(k)])
    else:
        c.read.what = {"pin": pb.READ_PIN, "temp": pb.READ_TEMP, "counter": pb.READ_COUNTER, "stack": pb.READ_STACK}[kind]; c.read.SetInParent()
    return c, kind

def run_valid(c, kind, tag):
    p, body, dt = send_cmd(c)
    if not check(body is not None, f"{tag}: no reply"): return None
    rep = pb.Report()
    try: rep.ParseFromString(body)
    except Exception as e: check(False, f"{tag}: reply does not parse: {e}"); return None
    state["count"] += 1
    if kind == "led": state["led"] = int(c.set_led.on); state["state"] = pb.STATE_RUN if c.set_led.on else pb.STATE_IDLE
    check(rep.status == pb.STATUS_OK, f"{tag}: status {rep.status}")
    check(rep.seq == c.seq, f"{tag}: seq {rep.seq} != {c.seq}")
    check(rep.state == state["state"], f"{tag}: state {rep.state} != {state['state']}")
    check(rep.HasField("detail"), f"{tag}: detail missing")
    d = rep.detail
    check(d.pin == bool(state["led"]), f"{tag}: pin {d.pin} != {state['led']}")
    if kind == "stack":
        check(0 < d.counter < 768, f"{tag}: stack {d.counter}"); stack_seen[0] = max(stack_seen[0], d.counter)
    else: check(d.counter == state["count"], f"{tag}: counter {d.counter} != {state['count']}")
    if kind == "echo":
        e = c.echo
        check(rep.label == e.text, f"{tag}: label {rep.label!r} != {e.text!r}")
        check(list(rep.samples) == list(e.samples), f"{tag}: samples differ")
        check(rep.reading_milli == e.value and d.echo_value == e.value, f"{tag}: value {rep.reading_milli}/{d.echo_value} != {e.value}")
    elif kind == "led": check(rep.label == "led" and not rep.samples and rep.reading_milli == 0, f"{tag}: led reply fields")
    elif kind == "temp": check(rep.label == "temp" and rep.reading_milli % 1000 == 0 and 0 < rep.reading_milli // 1000 < 4095, f"{tag}: temp {rep.reading_milli}")
    elif kind == "pin": check(rep.label == "pin", f"{tag}: label {rep.label!r}")
    elif kind == "counter": check(rep.label == "counter", f"{tag}: label {rep.label!r}")
    check(rep.timestamp_ms >= last_ts[0] or last_ts[0] > 2**31, f"{tag}: timestamp went back {rep.timestamp_ms} < {last_ts[0]}")
    last_ts[0] = rep.timestamp_ms
    dec_samples.append((len(p), d.decode_cycles, kind))
    if last_reply_len[0] is not None: enc_samples.append((last_reply_len[0], d.encode_cycles))
    last_reply_len[0] = len(body)
    rtts.append(dt)
    return rep

# ---- sync: read the counter (the board may have run before) -------------------------------------------
c, _ = valid_cmd("counter"); p, body, _ = send_cmd(c)
rep = pb.Report(); rep.ParseFromString(body); state["count"] = rep.detail.counter
c, _ = valid_cmd("led"); c.set_led.on = False; state["led"] = 0
state["count"] -= 0; run_valid(c, "led", "sync-led-off") 
last_reply_len[0] = None

# ---- 1. valid messages -------------------------------------------------------------------------------
t0 = time.time()
for i in range(a.valid):
    c, kind = valid_cmd(); run_valid(c, kind, f"valid {i} {kind}")
valid_pass = (a.valid, ok_n, fail_n); print(f"valid: {a.valid} messages, checks ok {ok_n}, failed {fail_n}, {time.time()-t0:.1f} s")
# full-size messages (worst case for the board's buffers)
for i in range(20):
    c, kind = valid_cmd("echo", full=True); run_valid(c, kind, f"full {i}")
full_dec = [d for (n, d, k) in dec_samples[-20:]]
full_len = len(c.SerializeToString())

# ---- 2. malformed frames, each followed by a valid message -------------------------------------------
def parses(b):
    try: pb.Command().ParseFromString(b); return True
    except Exception: return False

def make_bad(kind):
    """returns (frame bytes, expected status)"""
    DEC, BADF = pb.STATUS_DECODE_ERROR, pb.STATUS_BAD_FRAME
    if kind == "truncated":
        while True:
            c, _ = valid_cmd("echo", full=rng.random() < .5); c.echo.text = c.echo.text or "abc"
            if not c.echo.samples: c.echo.samples.append(7)
            p = c.SerializeToString(); cuts = [k for k in range(1, len(p)) if not parses(p[:k])]
            if cuts: k = rng.choice(cuts); return bytes([k]) + p[:k], DEC
    if kind == "wire type":
        v = rng.randrange(4)
        if v == 0: p = bytes([0x0A, 0x01, 0x05])                       # seq (varint field 1) sent as length-delimited
        elif v == 1: p = bytes([0x09]) + rng.randbytes(8)               # seq sent as fixed64
        elif v == 2: p = bytes([0x12, 0x05, 0x0D]) + rng.randbytes(4)   # set_led.on sent as fixed32
        else: p = bytes([0x08, 0x05, 0x1A, 0x05, 0x0D]) + rng.randbytes(4)  # echo.value sent as fixed32
        return bytes([len(p)]) + p, DEC
    if kind == "long list":
        c, _ = valid_cmd("echo"); c.echo.ClearField("samples"); c.echo.samples.extend([rng.randint(-100, 100) for _ in range(rng.randint(MAXS + 1, MAXS + 6))])
        p = c.SerializeToString(); return bytes([len(p)]) + p, DEC
    if kind == "long string":
        c, _ = valid_cmd("echo"); c.echo.ClearField("samples"); c.echo.text = rand_text(rng.randint(MAXT + 1, 20))
        p = c.SerializeToString(); return bytes([len(p)]) + p, DEC
    if kind == "bad varint":
        v = rng.randrange(3)
        if v == 0: p = bytes([0x08]) + b"\xff" * rng.randint(10, 14)                 # never ends, too long
        elif v == 1: p = bytes([0x08, 0x80, 0x80])                                  # message ends inside a varint
        else: p = bytes([0x12, 0x04, 0x08]) + b"\xff" * 3                            # inside set_led, too short for the varint
        return bytes([len(p)]) + p, DEC
    if kind == "length prefix":
        v = rng.randrange(3)
        c, _ = valid_cmd("echo"); p = c.SerializeToString()
        if v == 0: return bytes([rng.randint(RX_MAX + 5, 255)]) + p, BADF       # larger than the board's buffer
        if v == 1: return bytes([min(len(p) + rng.randint(1, 20), RX_MAX)]) + p, BADF   # longer than the bytes sent
        while True:                                                               # shorter: the cut-off message must be undecodable
            c, _ = valid_cmd("echo", full=True); c.echo.text = "xyz"; p = c.SerializeToString()
            cuts = [k for k in range(2, len(p)) if not parses(p[:k])]
            if cuts: k = rng.choice(cuts); return bytes([k]) + p, DEC
kinds = ["truncated", "wire type", "long list", "long string", "bad varint", "length prefix"]
bad_by_kind = {k: [0, 0] for k in kinds}   # [rejected as expected, total]
base_fail = fail_n
for i in range(a.bad):
    k = kinds[i % 6]; frame, want = make_bad(k)
    body, dt = exchange(frame, wait=1.0)
    bad_by_kind[k][1] += 1
    good = False
    if body is not None:
        rep = pb.Report()
        try:
            rep.ParseFromString(body)
            good = rep.status == want and not rep.HasField("detail")
            if not good and rep.status != pb.STATUS_OK: print(f"note {k} #{i}: status {rep.status} (wanted {want}) frame {frame.hex()}")
        except Exception: pass
    if check(good, f"malformed {i} ({k}): not rejected as expected, frame {frame.hex()}, reply {None if body is None else body.hex()}"): bad_by_kind[k][0] += 1
    ser.reset_input_buffer()
    c, kind = valid_cmd(); run_valid(c, kind, f"after malformed {i} ({k})")
bad_ok = sum(v[0] for v in bad_by_kind.values())
print("malformed:", ", ".join(f"{k} {v[0]}/{v[1]}" for k, v in bad_by_kind.items()), f"= {bad_ok}/{a.bad}")

# ---- 3. end checks: counter and the worst stack seen ----------------------------------------------------
c, kind = valid_cmd("counter"); run_valid(c, kind, "final counter")
for i in range(5):
    c, kind = valid_cmd("echo", full=True); run_valid(c, kind, "final full")
c, kind = valid_cmd("stack"); run_valid(c, kind, "final stack")

med = lambda x: statistics.median(x) if x else 0
dmed = med([d for n, d, k in dec_samples]); dmax = max(d for n, d, k in dec_samples)
emed = med([e for n, e in enc_samples]); emax = max(e for n, e in enc_samples)
# cycles per message size: bucket by length
def bucket(samples, key):
    out = {}
    for n, v in samples: out.setdefault(n // 10 * 10, []).append(v)
    return {k: (len(v), int(med(v))) for k, v in sorted(out.items())}
res = {"seed": a.seed, "protobuf": PBVER, "baud": a.baud, "valid": a.valid, "bad": a.bad, "checks_ok": ok_n, "checks_failed": fail_n,
       "malformed_rejected": bad_ok, "decode_cycles_median": dmed, "decode_cycles_max": dmax, "encode_cycles_median": emed, "encode_cycles_max": emax,
       "decode_full_median": med(full_dec), "full_command_bytes": full_len, "stack_peak_bytes": stack_seen[0],
       "rtt_ms_median": round(1000 * med(rtts), 2), "final_counter": state["count"],
       "decode_by_len": bucket([(n, d) for n, d, k in dec_samples], 0), "encode_by_reply_len": bucket(enc_samples, 0)}
print(json.dumps(res))
if a.json: json.dump(res, open(a.json, "w"), indent=1)
passed = fail_n == 0 and bad_ok == a.bad
print(f"checks: {ok_n} ok, {fail_n} failed; decode median {dmed} cycles (max {dmax}), encode median {emed} cycles (max {emax}), stack peak {stack_seen[0]} B")
print("NANOPB CHECK: " + ("PASS" if passed else "FAIL"))
sys.exit(0 if passed else 1)
