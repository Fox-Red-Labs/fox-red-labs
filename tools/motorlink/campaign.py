#!/usr/bin/env python3
"""Motor test campaign over the MotorVision link (our code; the board's guard in am13e230/foc-drv8376/frl_guard.h
bounds every run). Run it under the probe lock:

  python3 tools/frl/lock.py exec --serial <probe serial> --op motor-campaign -- python3 tools/motorlink/campaign.py <mode> ...

Modes: rate | cal | fwd HZ OUTDIR TAG | rev OUTDIR TAG | step OUTDIR TAG | gstep KP KI ACCEL OUTDIR TAG
       | obs OBSMODE HANDOVER_HZ SPEEDMAX_HZ REF_HZ CAP_S OUTDIR TAG | sweep OBSMODE REF_HZ OUTDIR TAG [STEPS]
       | hallfree OBSMODE TRIM_DEG REF_HZ CAP_S OUTDIR TAG | supply adapter12|pack20
The raw byte stream of a run is kept with the host time of every read, so a run is re-analysed offline
(tools/motorlink/campaign_analyse.py) without the board. Bytes are not parsed while the run is live.
"""
import math, json, struct, sys, time, pathlib, gzip
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import link as L

NAMES = ["speed_Hz", "I_A.value[0]", "I_A.value[1]", "I_A.value[2]", "VdcBus_V", "frlGuard.hallEdgesA",
         "frlGuard.hallEdgesB", "frlGuard.hallEdgesC", "frlGuard.state", "frlGuard.reason", "motorState",
         "faultMtrNow"]
EDGES = ["frlGuard.hallEdgesA", "frlGuard.hallEdgesB", "frlGuard.hallEdgesC"]
# fewer variables per poll means a higher rate for each: the board sends about 2,260 packets a second in all
RIPPLE = ["speed_Hz", "I_A.value[0]", "I_A.value[1]", "I_A.value[2]"] + EDGES + ["frlGuard.state"]
SWING = ["speed_Hz", "VdcBus_V"] + EDGES + ["frlGuard.state"]
GSTEP = ["speed_Hz"] + EDGES + ["frlGuard.state", "motorState", "Is_A"]
SWEEP = ["speed_Hz", "Is_A", "motorVars_M1.outVars.Idq_in_A.value[0]", "motorVars_M1.outVars.Idq_in_A.value[1]", "frlGuard.obsErr_deg", "frlGuard.state", "motorState"]
OBS = ["speed_Hz", "frlGuard.obsSpeed_Hz", "frlGuard.obsErr_deg", "frlGuard.onObs", "frlGuard.state", "motorState", "Is_A", "frlGuard.hallEdgesA"]
POST = ["frlGuard.state", "frlGuard.reason", "frlGuard.runMs", "frlGuard.peak_A", "motorState", "faultMtrNow",
        "VdcBus_V", "hallSensorData.flagCalValid", "frlGuard.cpuLoad_pct", "frlGuard.isrUs_max"]   # 10 of 13 per poll; the last two from guard version 7
SPEEDREF = "motorVars_M1.inputCtrl.speedRef_Hz"
RUN = L.RUN_FLAG


def raw_write(k, name, value):
    """a write without waiting for the reply: the live loop only collects bytes"""
    v = L.find(k.vars, name)
    t = v["type"]
    if t == "float" and not math.isfinite(float(value)):   # never send NaN or infinity to the board (guard suite, 2026-10-19)
        raise ValueError(f"refusing to write a non-finite value to {name}")
    data = bytes([0, 1 if value else 0]) if t == "bool" else struct.pack(">" + L.FMT[t][1], int(value) if t != "float" else float(value))
    k.send(L.WRITE_VAR, bytes([v["index"]]) + data)


def start_stream(k, names=NAMES):
    vs = [L.find(k.vars, n) for n in names]
    k.send(L.STOP_POLLING); k.read(0.05)
    k.buf = b""
    k.send(L.START_POLLING_1 + len(vs) - 1, bytes(v["index"] for v in vs))
    return vs


class Collector:
    """collects raw reads with the time each arrived; sends the heartbeat every 250 ms"""
    def __init__(self, k):
        self.k = k; self.chunks = []; self.beat = 0; self.last_beat = 0.0; self.events = []

    def pump(self, secs, beat=True):
        import os, select
        end = time.time() + secs
        while time.time() < end:
            now = time.time()
            if beat and now - self.last_beat >= 0.25:
                self.beat = (self.beat + 1) % 60000
                raw_write(self.k, "frlGuard.heartbeat", self.beat); self.last_beat = now
            r, _, _ = select.select([self.k.fd], [], [], 0.005)
            if r:
                try:
                    b = os.read(self.k.fd, 1 << 20)
                except BlockingIOError:
                    continue
                self.chunks.append((time.time(), b))

    def mark(self, what):
        self.events.append((time.time(), what)); return self.events[-1][0]


def parse(chunks, vs):
    """-> per variable name: list of (t, value). The XDS110's serial bridge hands the host the stream in bursts about
    65 ms apart, so the time a read arrived says little about when a sample was taken. The board sends every variable
    once per cycle at a steady rate, so sample k of a variable is placed at a + k / rate: rate from the first to the
    last arrival, a the latest start that never puts a sample after its own arrival. The offset against the host's
    own writes is therefore good to the burst gap (about 65 ms); differences inside a run are much finer."""
    by_index = {v["index"]: v for v in vs}
    raw = {v["name"]: [] for v in vs}
    carry = b""
    for tc, b in chunks:
        data = carry + b
        i = 0; n = len(data)
        while True:
            i = data.find(0x73, i)
            if i < 0 or i + 4 > n: break
            if data[i + 1] != L.POLLING_DATA: i += 1; continue
            v = by_index.get(data[i + 2])
            if v is None: i += 1; continue
            m = L.SIZE[v["type"]]
            if i + 4 + m > n: break
            if data[i + 3 + m] != L.END: i += 1; continue
            raw[v["name"]].append((tc, struct.unpack(L.FMT[v["type"]], data[i + 3:i + 3 + m])[0])); i += 4 + m
        carry = data[i:][-40:] if 0 <= i < n else b""
    rates = {}
    for nm, x in raw.items():
        if len(x) > 1: rates[nm] = (len(x) - 1) / (x[-1][0] - x[0][0])
    a = min(t - k / rates[nm] for nm, x in raw.items() if nm in rates for k, (t, _) in enumerate(x))
    return {nm: [(a + k / rates[nm], val) for k, (_, val) in enumerate(x)] if nm in rates else x for nm, x in raw.items()}


def save(outdir, tag, col, vs, meta):
    outdir = pathlib.Path(outdir); outdir.mkdir(parents=True, exist_ok=True)
    with gzip.open(outdir / f"{tag}.raw.gz", "wb") as f:
        for t, b in col.chunks:
            f.write(struct.pack("<dI", t, len(b)) + b)
    meta = dict(meta, names=[v["name"] for v in vs], events=col.events)
    (outdir / f"{tag}.meta.json").write_text(json.dumps(meta))


def snapshot(k, names, secs=0.6):
    return {n.split(".")[-1]: v for n, v in k.poll(names, secs).items()}


def one_run(k, tag, outdir, ref_hz, cap_ms, plan, names, tail=1.5):
    """start a run at ref_hz with the cap, collect the stream; plan = [(runtime_s, fn(col))] actions at run time.
    Always ends with the run flag off if the guard has not stopped it already."""
    global PRE
    PRE = snapshot(k, POST + ["frlGuard.busMin_V", "frlGuard.busMax_V"], 0.6)
    if PRE.get("faultMtrNow"):   # a fault from the last run stays latched in TI's state machine; clear it, keep the record
        print("clearing fault word", PRE["faultMtrNow"], "left by the previous run", flush=True)
        raw_write(k, "motorVars_M1.inputCtrl.flagClearFaults", True); k.read(0.3)
        raw_write(k, "motorVars_M1.inputCtrl.flagClearFaults", False); k.read(0.1)
        PRE = snapshot(k, POST + ["frlGuard.busMin_V", "frlGuard.busMax_V"], 0.6)
    if PRE.get("state") not in (0, 3) or not PRE.get("flagCalValid") or not PRE.get("busMin_V", 10) <= PRE.get("VdcBus_V", 0) <= PRE.get("busMax_V", 14.5) or PRE.get("faultMtrNow"):
        raise SystemExit(f"not ready: {PRE}")
    raw_write(k, "frlGuard.capMs", cap_ms); k.read(0.02)
    raw_write(k, SPEEDREF, ref_hz); k.read(0.02)
    vs = start_stream(k, names)
    col = Collector(k)
    col.pump(0.3)
    t0 = col.mark("run_flag_write")
    raw_write(k, RUN, True)
    col.last_beat = 0
    try:
        for at, fn in plan:
            col.pump(max(0, t0 + at - time.time()))
            fn(col)
        col.pump(max(0, t0 + cap_ms / 1000 + tail - time.time()))
    finally:
        raw_write(k, RUN, False); col.pump(0.3, beat=False)
        k.send(L.STOP_POLLING); col.pump(0.1, beat=False)
    post = snapshot(k, POST, 0.6)
    save(outdir, tag, col, vs, {"ref_hz": ref_hz, "cap_ms": cap_ms, "t0": t0, "post": post, "pre": PRE})
    print(tag, "post", post, flush=True)
    return col, vs, t0, post


PRE = {}


def main():
    mode = sys.argv[1]
    k = L.Link()
    try:
        if mode == "rate":
            vs = start_stream(k); col = Collector(k); t0 = time.time(); col.pump(3.0)
            raw_write(k, "frlGuard.heartbeat", 1)
            k.send(L.STOP_POLLING); col.pump(0.1, beat=False)
            p = parse(col.chunks, vs); dt = col.chunks[-1][0] - col.chunks[0][0]
            nb = sum(len(b) for _, b in col.chunks)
            print("bytes", nb, "secs", round(dt, 2), {n.split('.')[-1]: round(len(x) / dt) for n, x in p.items()})
            print("last", {n.split('.')[-1]: x[-1][1] for n, x in p.items() if x})
        elif mode == "cal":
            f0 = snapshot(k, ["faultMtrNow"], 0.4).get("faultMtrNow")
            if f0:   # a fault latched at boot (the driver's nFAULT while the supply came up) refuses the start; clear it, keep the record
                print("clearing fault word", f0, "before calibration", flush=True)
                raw_write(k, "motorVars_M1.inputCtrl.flagClearFaults", True); k.read(0.3)
                raw_write(k, "motorVars_M1.inputCtrl.flagClearFaults", False); k.read(0.1)
            k.write("motorVars_M1.inputCtrl.flagStartHallCal", True)
            k.write(RUN, True, allow_run=True)
            t0 = time.time()
            n = 0
            while time.time() - t0 < 720:
                n += 1; k.write("frlGuard.heartbeat", n % 60000)
                s = snapshot(k, ["frlGuard.state", "frlGuard.reason", "VdcBus_V", "hallSensorData.flagCalValid", "faultMtrNow"], 0.25)
                if int(time.time() - t0) % 15 == 0: print(f"{time.time() - t0:6.1f}s", s, flush=True)
                if s.get("state") in (0, 3) and time.time() - t0 > 1.0:
                    print("end", time.time() - t0, s); break
        elif mode == "fwd":   # fwd HZ OUTDIR TAG
            hz, outdir, tag = float(sys.argv[2]), sys.argv[3], sys.argv[4]
            one_run(k, tag, outdir, hz, 20000, [], RIPPLE)
        elif mode == "rev":   # rev OUTDIR TAG: settle at +20, then reference -20 at 13 s of run time
            outdir, tag = sys.argv[2], sys.argv[3]
            def go(col):
                col.mark("ref_write_before"); raw_write(k, SPEEDREF, -20.0); col.mark("ref_write_after")
            one_run(k, tag, outdir, 20.0, 28000, [(13.0, go)], SWING)
        elif mode == "step":  # step OUTDIR TAG: settle at +20, then reference +30 at 13 s
            outdir, tag = sys.argv[2], sys.argv[3]
            def go(col):
                col.mark("ref_write_before"); raw_write(k, SPEEDREF, 30.0); col.mark("ref_write_after")
            one_run(k, tag, outdir, 20.0, 28000, [(13.0, go)], SWING)
        elif mode == "gstep":  # gstep KP KI ACCEL OUTDIR TAG: designed speed gains, settle at 10 Hz, +5 Hz step at 14 s
            kp, ki, acc, outdir, tag = float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]), sys.argv[5], sys.argv[6]
            for n, v in (("motorSetVars_M1.Kp_spd", kp), ("motorSetVars_M1.Ki_spd", ki), ("motorSetVars_M1.accelerationMax_Hzps", acc)):
                k.write(n, v)   # TI applies Kp_spd and Ki_spd in its background loop while in "control run" (updateControllers)
            gains = snapshot(k, ["motorSetVars_M1.Kp_spd", "motorSetVars_M1.Ki_spd", "motorSetVars_M1.accelerationMax_Hzps"], 0.4)
            print("gains read back", gains, flush=True)
            def go(col):
                col.mark("ref_write_before"); raw_write(k, SPEEDREF, 15.0); col.mark("ref_write_after")
            col, vs, t0, post = one_run(k, tag, outdir, 10.0, 20000, [(14.0, go)], GSTEP)
            p = pathlib.Path(outdir) / f"{tag}.meta.json"
            m = json.loads(p.read_text()); m.update(gains=gains, kp=kp, ki=ki, accel=acc, lo=10.0, hi=15.0); p.write_text(json.dumps(m))
        elif mode == "obs":  # obs OBSMODE HANDOVER_HZ SPEEDMAX_HZ REF_HZ CAP_S OUTDIR TAG: TI observer beside the Halls
            om, ho, smax, ref, cap = int(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5]), float(sys.argv[6])
            outdir, tag = sys.argv[7], sys.argv[8]
            for n, v in (("frlGuard.obsMode", om), ("frlGuard.handover_Hz", ho), ("frlGuard.speedMax_Hz", smax)):
                k.write(n, v)
            cfg = snapshot(k, ["frlGuard.obsMode", "frlGuard.handover_Hz", "frlGuard.speedMax_Hz", "frlGuard.version"], 0.4)
            print("observer config read back", cfg, flush=True)
            if cfg.get("version") != L.guard_version(): raise SystemExit(f"board is not on guard version {L.guard_version()}")
            col, vs, t0, post = one_run(k, tag, outdir, ref, int(cap * 1000), [], OBS)
            extra = snapshot(k, ["frlGuard.obsErrPk_deg", "frlGuard.onObs", "frlGuard.obsTrim_deg"], 0.4)
            print(tag, "observer", extra, flush=True)
            p = pathlib.Path(outdir) / f"{tag}.meta.json"
            m = json.loads(p.read_text()); m.update(cfg=cfg, obs_post=extra); p.write_text(json.dumps(m))
        elif mode == "sweep":  # sweep OBSMODE REF_HZ OUTDIR TAG: angle offset steps in control run, Halls drive
            om, ref, outdir, tag = int(sys.argv[2]), float(sys.argv[3]), sys.argv[4], sys.argv[5]
            steps = [float(x) for x in sys.argv[6].split(",")] if len(sys.argv) > 6 else [0, -45, -30, -15, 0, 15, 30, 45, 0]
            for n, v in (("frlGuard.obsMode", om), ("frlGuard.handover_Hz", 0.0), ("frlGuard.hallFree", 0), ("frlGuard.angleAdj_deg", 0.0)):
                k.write(n, v)
            def at(d):
                def go(col):
                    col.mark(f"adj {d}"); raw_write(k, "frlGuard.angleAdj_deg", float(d))
                return go
            plan = [(11.0 + 2.5 * i, at(d)) for i, d in enumerate(steps)]
            if 11.0 + 2.5 * len(steps) > 34.0: raise SystemExit("too many steps for the 35 s cap")
            try:
                col, vs, t0, post = one_run(k, tag, outdir, ref, 35000, plan, SWEEP)
            finally:
                k.write("frlGuard.angleAdj_deg", L.hall_adj_default())   # back to the guard's boot value (revision H: 60), not 0
            p = pathlib.Path(outdir) / f"{tag}.meta.json"
            m = json.loads(p.read_text()); m.update(steps=steps, step_s=2.5, first_s=11.0, obsMode=om); p.write_text(json.dumps(m))
        elif mode == "hallfree":  # hallfree OBSMODE TRIM_DEG REF_HZ CAP_S OUTDIR TAG: observer drives from the start
            om, trimd, ref, cap, outdir, tag = int(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5]), sys.argv[6], sys.argv[7]
            k.write("motorVars_M1.inputCtrl.flagEnableFlyingStart", False)  # a noisy observer speed at standstill must not skip the start
            for n, v in (("frlGuard.obsMode", om), ("frlGuard.obsTrimSet_deg", trimd), ("frlGuard.angleAdj_deg", 0.0),
                         ("frlGuard.handover_Hz", 0.0), ("frlGuard.speedMax_Hz", max(40.0, ref)), ("frlGuard.hallFree", 1)):
                k.write(n, v)
            cfg = snapshot(k, ["frlGuard.obsMode", "frlGuard.hallFree", "frlGuard.obsTrimSet_deg", "frlGuard.version"], 0.4)
            print("hall-free config read back", cfg, flush=True)
            if cfg.get("version") != L.guard_version() or cfg.get("hallFree") != 1: raise SystemExit(f"not set: {cfg}")
            try:
                col, vs, t0, post = one_run(k, tag, outdir, ref, int(cap * 1000), [], OBS)
            finally:
                k.write("frlGuard.hallFree", 0); k.write("frlGuard.angleAdj_deg", L.hall_adj_default())
                k.write("motorVars_M1.inputCtrl.flagEnableFlyingStart", True)   # boot value (mtr1_init.c): left false, the next Hall start fails (TI fault 1024, 2026-10-19)
            extra = snapshot(k, ["frlGuard.obsErrPk_deg"], 0.4)
            print(tag, "referee", extra, flush=True)
            p = pathlib.Path(outdir) / f"{tag}.meta.json"
            m = json.loads(p.read_text()); m.update(cfg=cfg, obs_post=extra); p.write_text(json.dumps(m))
        elif mode == "supply":  # supply adapter12 | pack20: set the guard's bus window for the supply in use
            win = {"adapter12": (10.0, 14.5), "pack20": (15.5, 21.5)}[sys.argv[2]]
            k.write("frlGuard.busMin_V", win[0]); k.write("frlGuard.busMax_V", win[1])
            got = snapshot(k, ["frlGuard.busMin_V", "frlGuard.busMax_V", "VdcBus_V", "frlGuard.version"], 0.4)
            print("bus window", got, flush=True)
            if got.get("version") != L.guard_version() or abs(got.get("busMin_V", 0) - win[0]) > 0.01: raise SystemExit("not set")
        else:
            raise SystemExit("unknown mode")
    finally:
        k.close()


if __name__ == "__main__":
    main()
