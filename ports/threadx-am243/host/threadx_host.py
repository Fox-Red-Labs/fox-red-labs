#!/usr/bin/env python3
"""Drive the ThreadX image on the LP-AM243 over its serial port and check what the kernel does.

  threadx_host.py run <image.out> <log> [--port <console>] [--phase 30]   load the image (RAM only), run every check, write the log
  threadx_host.py quick <image.out> [--port ...]                                            load, print the banner and one STAT/DIAG, stop

The board answers one line per command: STAT (the upstream sample's counters and ThreadX's tick, with the core's cycle counter),
LAT / LATR (10,000 timer-interrupt to thread latencies), PI1 / PI0 (priority inheritance on and off), SLICE (time slicing),
CSW (context switch), TMR (periodic timer callback), STK (stack use). Checks are lines starting PASS or FAIL; the last line is
"RESULT <passed> of <total>"."""
import os, re, subprocess, sys, time, argparse
import serial

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
def find_ccs_run():
    """CCStudio's scripting run.sh: FRL_CCS (the ccs folder) first, then the usual TI install folders."""
    import glob
    ccs = os.environ.get("FRL_CCS", "")
    if ccs:
        for c in (os.path.join(ccs, "scripting", "run.sh"), os.path.join(ccs, "ccs", "scripting", "run.sh"), ccs):
            if os.path.isfile(c) and c.endswith("run.sh"): return c
    roots = ["/Applications/ti", os.path.expanduser("~/ti")] + ([os.environ["FRL_TI_ROOT"]] if os.environ.get("FRL_TI_ROOT") else [])
    for r in roots:
        hits = sorted(glob.glob(os.path.join(r, "ccs*", "ccs", "scripting", "run.sh")))
        if hits: return hits[-1]
    sys.exit("CCStudio scripting/run.sh not found: install CCStudio or set FRL_CCS to its ccs folder")
def default_port():
    """The probe's second serial port: FRL_PORT, else the only /dev/cu.usbmodem*1 present, else stop with a message."""
    import glob
    p = os.environ.get("FRL_PORT")
    if p: return p
    hits = sorted(glob.glob("/dev/cu.usbmodem*1"))
    if len(hits) == 1: return hits[0]
    sys.exit("set FRL_PORT or pass --port: %s" % ("several probes found: " + ", ".join(hits) if hits else "no /dev/cu.usbmodem*1 console found"))
RUN = None; RAM_RUN = os.path.join(REPO, "am243x", "tools", "ram_run.js")
CPU_MHZ = 799.98          # R5F core 0, 31-point fit against the Mac clock (am243x/README.md)
TICK_HZ = 1000


class Board:
    def __init__(self, port, log):
        self.p = port; self.log = log; self.buf = b""
    def w(self, s):
        self.log.write(s + "\n"); self.log.flush(); print(s, flush=True)
    def readline(self, timeout):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            i = self.buf.find(b"\n")
            if i >= 0:
                line = self.buf[:i].decode("latin-1").strip("\r"); self.buf = self.buf[i + 1:]
                if line.strip(): return line
                continue
            self.buf += self.p.read(256)
        return None
    def cmd(self, line, until, timeout=15):
        """send one command, return the list of lines up to and including the first one that starts with `until`"""
        self.p.reset_input_buffer(); self.buf = b""
        t_send = time.monotonic()
        self.p.write((line + "\n").encode()); self.p.flush()
        out = []
        end = t_send + timeout
        while time.monotonic() < end:
            l = self.readline(max(0.05, end - time.monotonic()))
            if l is None: break
            out.append(l); self.log.write("  < " + l + "\n")
            if l.startswith(until): break
        t_recv = time.monotonic()
        return out, (t_send + t_recv) / 2


def kv(line):
    return {k: float(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)}


def load(image, port_name, log):
    port = serial.Serial(port_name, 115200, timeout=0.2)
    time.sleep(0.5); port.reset_input_buffer()
    r = subprocess.run([RUN or find_ccs_run(), RAM_RUN, image], capture_output=True, text=True, timeout=240)
    if "FRL_RUN" not in r.stdout:
        sys.exit("load failed:\n" + r.stdout[-800:] + r.stderr[-800:])
    b = Board(port, log)
    t0 = time.monotonic(); banner = []
    while time.monotonic() - t0 < 20:
        l = b.readline(1.0)
        if l is None: continue
        banner.append(l); log.write("  < " + l + "\n")
        if "READY" in l: break
    return b, banner, time.monotonic() - t0


def run(image, logpath, port_name, phase):
    log = open(logpath, "w")
    b, banner, boot_s = load(image, port_name, log)
    b.w("# threadx_host run, image %s, %s" % (os.path.basename(image), time.strftime("%Y-%m-%d %H:%M:%S")))
    if not any("READY" in l for l in banner):
        b.w("FAIL no READY banner; saw: %r" % banner[-5:]); b.w("RESULT 0 of 1"); sys.exit(1)
    total = [0, 0]
    def check(ok, what):
        total[1] += 1
        if ok: total[0] += 1
        b.w(("PASS " if ok else "FAIL ") + what)
    check(True, "banner: %s (%.2f s after the load returned)" % ([l for l in banner if "READY" in l][0], boot_s))

    # --- phase A: the sample's counters against ticks, sampled once a second while the 10,000-event latency run is going
    out, _ = b.cmd("DIAG", "DIAG", 3); b.w("  " + (out[-1] if out else "no DIAG"))
    out, _ = b.cmd("LAT", "LAT", 3); check(any("LAT started" in l for l in out), "latency run started")
    samples = []
    t_phase = time.monotonic()
    nxt = t_phase
    while time.monotonic() - t_phase < phase:
        nxt += 1.0
        out, tm = b.cmd("STAT", "STAT", 3)
        if out and out[-1].startswith("STAT"):
            d = kv(out[-1]); d["host"] = tm; samples.append(d)
        dt = nxt - time.monotonic()
        if dt > 0: time.sleep(dt)
    n = len(samples)
    check(n >= phase - 2, "%d STAT lines in %d s" % (n, phase))
    b.w("  first %s" % {k: int(v) for k, v in samples[0].items() if k != "host"})
    b.w("  last  %s" % {k: int(v) for k, v in samples[-1].items() if k != "host"})
    # tick rate against the Mac clock: least-squares slope of ticks over host time
    xs = [s["host"] - samples[0]["host"] for s in samples]; ys = [s["ticks"] - samples[0]["ticks"] for s in samples]
    mx = sum(xs) / n; my = sum(ys) / n
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)
    check(abs(slope - TICK_HZ) / TICK_HZ < 0.002, "tick rate %.3f Hz against the Mac clock over %.1f s (expected %d, limit 0.2 percent)" % (slope, xs[-1], TICK_HZ))
    # core clock against ticks: unwrap the 32-bit cycle counter
    cyc = 0; prev = samples[0]["pmu"]
    for s in samples[1:]:
        cyc += (int(s["pmu"]) - int(prev)) & 0xFFFFFFFF; prev = s["pmu"]
    dticks = samples[-1]["ticks"] - samples[0]["ticks"]
    b.w("  core cycles per tick %.1f (%.3f MHz at the tick rate above)" % (cyc / dticks, cyc / dticks * slope / 1e6))
    check(abs(cyc / dticks * slope / 1e6 - CPU_MHZ) / CPU_MHZ < 0.002, "cycle counter against ticks: %.3f MHz (expected %.2f within 0.2 percent)" % (cyc / dticks * slope / 1e6, CPU_MHZ))
    # counter ratios at every sample
    worst = {"c0": 0, "c5": 0, "c34": 0, "c67": 0, "cb": 0}; q_bad = 0; adv_bad = 0; qmin = 0; qmax = 0
    for i, s in enumerate(samples):
        T = s["ticks"]
        worst["c0"] = max(worst["c0"], abs(s["c0"] - (T // 10 + 1)))
        worst["c5"] = max(worst["c5"], abs(s["c5"] - s["c0"]))
        worst["c34"] = max(worst["c34"], abs(s["c3"] + s["c4"] - T / 2))
        worst["c67"] = max(worst["c67"], abs(s["c6"] + s["c7"] - T / 2))
        worst["cb"] = max(worst["cb"], abs(s["cb"] - T // 100))
        dq = s["m1"] - s["m2"]; qmin = min(qmin, dq); qmax = max(qmax, dq)
        # exact invariant: in a non-empty queue the front message is the number received (R), the last one plus one the number sent (S);
        # each of the sample's own counters is behind the kernel's by 0 or 1 (a service returned, the increment has not run yet)
        if s["q"] > 0:
            e1 = s["ql"] + 1 - s["m1"]; e2 = s["qf"] - s["m2"]
            if s["ql"] + 1 - s["qf"] != s["q"] or e1 not in (0, 1) or e2 not in (0, 1): q_bad += 1
        elif dq not in (-1, 0, 1): q_bad += 1
        if not (-1 <= dq <= 101) or s["c1"] < s["m1"] or s["c2"] < s["m2"]: q_bad += 1
        if i and (s["c1"] <= samples[i - 1]["c1"] or s["c2"] <= samples[i - 1]["c2"]): adv_bad += 1
    check(worst["c0"] <= 1, "thread 0 counter = ticks/10 + 1: largest difference %.0f over %d samples" % (worst["c0"], n))
    check(worst["c5"] <= 1, "thread 5 (event flag) follows thread 0: largest difference %.0f" % worst["c5"])
    check(worst["c34"] <= 4, "threads 3+4 (semaphore, 2-tick hold) = ticks/2: largest difference %.1f" % worst["c34"])
    check(worst["c67"] <= 4, "threads 6+7 (mutex, 2-tick hold) = ticks/2: largest difference %.1f" % worst["c67"])
    check(q_bad == 0, "queue, exact, read with interrupts off: front message = messages received and last message + 1 = messages sent, the sample's two counters are behind those by 0 or 1 each, and the difference is within -1 and 101 (%d bad of %d STAT samples; difference seen %d to %d)" % (q_bad, n, qmin, qmax))
    check(adv_bad == 0, "threads 1 and 2 (time-sliced pair) advance in every one-second step (%d bad)" % adv_bad)
    check(worst["cb"] <= 1, "periodic timer callback count = ticks/100: largest difference %.0f" % worst["cb"])
    msgs = (samples[-1]["m1"] - samples[0]["m1"]) / (xs[-1])
    b.w("  queue throughput %.0f messages per second between threads 1 and 2 (time-sliced pair, queue of 100)" % msgs)
    # latency
    lat = {}
    for _ in range(30):
        out, _ = b.cmd("LATR", ("LATR END", "LATR running"), 5)
        if any(l.startswith("LATR END") for l in out):
            for l in out:
                m = re.match(r"LATR (\w+) n=(\d+) min=(\d+) median=(\d+) p99=(\d+) max=(\d+)", l)
                if m: lat[m.group(1)] = {k: int(v) for k, v in zip(("n", "min", "median", "p99", "max"), m.groups()[1:])}
            break
        time.sleep(1)
    check("total_cycles" in lat and lat["total_cycles"]["n"] == 10000, "latency run finished with 10,000 events")
    for k in ("to_isr_cycles", "isr_to_thread_cycles", "total_cycles"):
        if k in lat:
            v = lat[k]
            b.w("  LATENCY %s n=%d min=%d median=%d p99=%d max=%d cycles = median %.2f us, worst %.2f us" % (k, v["n"], v["min"], v["median"], v["p99"], v["max"], v["median"] / CPU_MHZ, v["max"] / CPU_MHZ))
    if "total_cycles" in lat:
        check(lat["total_cycles"]["max"] < 40 * CPU_MHZ, "worst interrupt-to-thread latency %.2f us is under 40 us" % (lat["total_cycles"]["max"] / CPU_MHZ))
    # queue invariant sampler: 1,000,000 snapshots taken from a 20 kHz timer interrupt (interrupts off, random instruction)
    out, _ = b.cmd("QS", "QS", 3)
    check(any(l.startswith("QS started") for l in out), "queue sampler started")
    qr = None
    t_q = time.monotonic()
    while time.monotonic() - t_q < 120:
        time.sleep(5)
        out, _ = b.cmd("QR", ("QR END", "QR running"), 8)
        if any(l.startswith("QR END") for l in out): qr = out; break
    if qr:
        head = kv([l for l in qr if l.startswith("QR n=")][0]); fb = [l for l in qr if l.startswith("QR first_bad")]
        eline = [l for l in qr if l.startswith("QR e_nonempty")][0]
        for l in qr:
            if l.startswith("QR ") or l.startswith("QH "): b.w("  " + l)
        raw = {int(m.group(1)): int(m.group(2)) for l in qr for m in [re.match(r"QH raw (-?\d+) (\d+)", l)] if m}
        check(head["n"] == 1000000 and head["bad"] == 0 and head["bad_count_mismatch"] == 0,
              "queue invariant over %d interrupt-time snapshots: %d bad (front, last, enqueued count and both counters' offsets all consistent)" % (head["n"], head["bad"]))
        check(head["raw_min"] >= -1 and head["raw_max"] <= 101 and head["raw_out"] == 0,
              "sent minus received over %d snapshots: smallest %d, largest %d (bound -1 to 101); -1 seen %d times, 101 seen %d times" % (head["n"], head["raw_min"], head["raw_max"], raw.get(-1, 0), raw.get(101, 0)))
    else:
        check(False, "queue sampler gave no answer"); check(False, "queue sampler gave no answer")
    # priority inheritance
    out, _ = b.cmd("PI1", "PI ", 10)
    d1 = kv(out[-1]) if out else {}
    out, _ = b.cmd("PI0", "PI ", 10)
    d0 = kv(out[-1]) if out else {}
    check(d1.get("done") == 1 and d1.get("h_ok") == 1 and d1.get("l_prio_min") == 5 and d1.get("m_count_at_h_acquire") == 0,
          "priority inheritance on: low thread boosted to priority 5, medium thread ran 0 counts before the high thread got the mutex (waited %d ticks)" % d1.get("h_wait_ticks", -1))
    check(d0.get("done") == 1 and d0.get("h_ok") == 1 and d0.get("l_prio_min") == 7 and d0.get("m_count_at_h_acquire", 0) > 0,
          "control, inheritance off: low thread stayed at 7, medium thread ran %d counts first (high thread waited %d ticks)" % (d0.get("m_count_at_h_acquire", -1), d0.get("h_wait_ticks", -1)))
    # time slicing
    out, _ = b.cmd("SLICE", "SLICE t1", 15)
    s = [kv(l) for l in out if l.startswith("SLICE t")]
    if len(s) == 2:
        ratio = s[0]["count"] / s[1]["count"]
        runs = [x["ticks_seen"] / (x["jumps"] + 1) for x in s]
        check(all(x["jump_median"] == 11 for x in s) and all(9 <= r <= 11 for r in runs) and all(95 <= x["jumps"] <= 105 for x in s),
              "time slice 10 ticks: each thread runs %.1f and %.1f ticks at a time (%d and %d slices in 2,000 ticks); the tick count it sees jumps by %d and %d when it resumes (10 for the other thread's slice, 1 for the tick that ended its own)" % (runs[0], runs[1], s[0]["jumps"], s[1]["jumps"], s[0]["jump_median"], s[1]["jump_median"]))
        check(0.9 <= ratio <= 1.1 and abs(s[0]["ticks_seen"] - s[1]["ticks_seen"]) <= 0.1 * 2000,
              "equal share between the two equal-priority threads: loop counts %.0f and %.0f (ratio %.3f), ticks seen %d and %d of 2000" % (s[0]["count"], s[1]["count"], ratio, s[0]["ticks_seen"], s[1]["ticks_seen"]))
    else:
        check(False, "time slice test gave no answer")
    # context switch
    out, _ = b.cmd("CSW", "CSW", 15)
    cs = kv(out[-1]) if out and out[-1].startswith("CSW") else {}
    if cs:
        per = {k: cs[k] / 2000.0 for k in ("min_cycles", "median_cycles", "mean_cycles", "max_cycles")}
        check(cs.get("ok") == 1 and cs["switches"] == 200000, "context switch, 200,000 switches in 100 batches: min %.1f median %.1f mean %.1f max %.1f cycles per switch (median %.3f us)" % (per["min_cycles"], per["median_cycles"], per["mean_cycles"], per["max_cycles"], per["median_cycles"] / CPU_MHZ))
    else:
        check(False, "context switch test gave no answer")
    out, _ = b.cmd("CSW2", "CSW2", 15)
    c2 = kv(out[-1]) if out and out[-1].startswith("CSW2") else {}
    if c2:
        p2 = {k: c2[k] / 2000.0 for k in ("min_cycles", "median_cycles", "mean_cycles", "max_cycles")}
        check(c2.get("ok") == 1, "semaphore ping-pong (the SDK FreeRTOS example's pattern), 200,000 switches: min %.1f median %.1f mean %.1f max %.1f cycles per switch (median %.3f us)" % (p2["min_cycles"], p2["median_cycles"], p2["mean_cycles"], p2["max_cycles"], p2["median_cycles"] / CPU_MHZ))
    else:
        check(False, "semaphore ping-pong test gave no answer")
    # periodic timer callback
    out, tm = b.cmd("TMR", "TMR", 5)
    t = kv(out[-1]) if out and out[-1].startswith("TMR") else {}
    if t:
        us = t["mean_cycles"] / CPU_MHZ
        check(abs(us - 100000.0) / 100000.0 < 0.002, "timer callback every 100 ticks: mean period %.1f us over %d calls, min %.1f us, max %.1f us (expected 100000)" % (us, t["n"], t["min_cycles"] / CPU_MHZ, t["max_cycles"] / CPU_MHZ))
    else:
        check(False, "timer callback test gave no answer")
    # stacks
    out, _ = b.cmd("STK", "STK END", 10)
    rows = [l for l in out if l.startswith("STK ") and "size=" in l]
    bad = []
    for l in rows:
        m = re.match(r"STK (.+?) (?:prio=\d+ )?size=(\d+) (?:used_checker=(\d+) )?used_scan=(\d+)", l)
        if m:
            size = int(m.group(2)); used = max(int(m.group(3) or 0), int(m.group(4)))
            b.w("  STACK %-18s size %5d used %4d (%d percent) [checker %s, fill scan %s]" % (m.group(1), size, used, 100 * used // size, m.group(3), m.group(4)))
            if used >= 0.8 * size: bad.append(m.group(1))
    check(len(rows) >= 12 and not bad, "stack high-water marks for %d stacks, none above 80 percent%s" % (len(rows), (" (over: %s)" % ", ".join(bad)) if bad else ""))
    # still alive
    out, _ = b.cmd("STAT", "STAT", 3)
    d = kv(out[-1]) if out else {}
    check(d.get("ticks", 0) > samples[-1]["ticks"] and d.get("c0", 0) > samples[-1]["c0"], "kernel still running after every test: tick %d, thread 0 counter %d" % (d.get("ticks", 0), d.get("c0", 0)))
    b.w("RESULT %d of %d" % tuple(total))
    log.close()
    return 0 if total[0] == total[1] else 1


def quick(image, port_name):
    log = open("/dev/null", "w")
    b, banner, boot_s = load(image, port_name, log)
    print("banner:", banner, "%.2f s" % boot_s)
    for c in (os.environ.get("QUICK_CMDS", "DIAG,STAT,DIAG,STAT")).split(","):
        out, _ = b.cmd(c, c, 5); print(c, out)
        time.sleep(1)


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("mode", choices=["run", "quick"]); a.add_argument("image"); a.add_argument("log", nargs="?")
    a.add_argument("--port", default=None); a.add_argument("--phase", type=int, default=30)
    x = a.parse_args(); x.port = x.port or default_port()
    if x.mode == "quick": quick(os.path.abspath(x.image), x.port)
    else: sys.exit(run(os.path.abspath(x.image), x.log, x.port, x.phase))
