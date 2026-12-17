#!/usr/bin/env python3
"""Proof run for ThreadX on the LP-MSPM0L1306: drives the board's console over its serial port and prints PASS and FAIL lines.
  python3 host/threadx_test.py --port /dev/cu.usbmodem<probe serial>1 --log logs/run1 [--flash <probe serial> --image out/test/threadx.out] [--clock-seconds 330]
Order of work: optional flash, the checks (priority order, mutex with and without inheritance, queue counts, stack margins, benchmarks), then a clock
window: the board's tick count against the Mac's clock, a straight-line fit through one point every 3 s (5 minutes or more).
Ends with 'RESULT n of m'. Needs pyserial. Sends one byte at a time, 3 ms apart, because the UART's receive FIFO holds 4 bytes."""
import argparse, json, os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__))
import tx

ap = argparse.ArgumentParser()
ap.add_argument("--port", required=True); ap.add_argument("--log", required=True)
ap.add_argument("--flash"); ap.add_argument("--image")
ap.add_argument("--clock-seconds", type=float, default=330); ap.add_argument("--rounds-order", type=int, default=200)
ap.add_argument("--rounds-pi", type=int, default=20); ap.add_argument("--queue", type=int, nargs="*", default=[1000, 20000])
ap.add_argument("--no-checks", action="store_true", help="benchmarks and clock only")
a = ap.parse_args()

here = os.path.dirname(os.path.abspath(__file__)); repo = os.path.abspath(os.path.join(here, "..", "..", ".."))
if a.flash:
    r = subprocess.run([sys.executable, os.path.join(repo, "tools/frl/frl.py"), "flash", "--board", "mspm0l1306", "--image", a.image, "--probe", a.flash],
                       capture_output=True, text=True)
    print(r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr.strip()); time.sleep(1.5)
board = tx.Board(a.port); raw = open(a.log + ".raw", "w"); out = open(a.log + ".txt", "w")
n_pass = n_all = 0
def say(s):
    print(s); out.write(s + "\n"); out.flush()
def check(name, ok, detail=""):
    global n_pass, n_all
    n_all += 1; n_pass += bool(ok)
    say(f"{'PASS' if ok else 'FAIL'} {name}" + (f"  ({detail})" if detail else ""))
def line(text, tag, nth=0):
    ls = [l for l in text.splitlines() if l.startswith(tag)]
    return ls[nth] if len(ls) > nth else ""
def num(l): return tx.fields(l)

say(f"ThreadX on the LP-MSPM0L1306, run started {time.strftime('%Y-%m-%d %H:%M:%S')} (Mac time)")
t = board.cmd("V", log=raw); l = line(t, "#VERSION"); say(l)
check("version", "ThreadX 6.5.2" in l and num(l).get("tick_hz") == 1000, l)
if not a.no_checks:
    n = a.rounds_order; t = board.cmd("O", n, log=raw, timeout=30); f = num(line(t, "#ORDER")); say(line(t, "#ORDER"))
    check(f"priority order, {n} rounds (resumed lo, mid, hi; ran hi, mid, lo)", f.get("ok") == n and f.get("bad") == 0 and f.get("timeouts") == 0 and f.get("not_suspended") == 0)
    n = a.rounds_pi; t = board.cmd("P", n, log=raw, timeout=60)
    for i, (mode, inh) in enumerate((("inherit", True), ("none", False))):
        l = line(t, "#PI", i); say(l); f = num(l)
        check(f"mutex {mode}: order {'lo, hi, mid' if inh else 'mid, lo, hi'} in {n} of {n} rounds", f.get("order_ok") == n and f.get("order_bad") == 0 and f.get("timeouts") == 0)
        check(f"mutex {mode}: lo thread's priority while it holds the mutex is {4 if inh else 12} in {n} of {n} rounds", f.get("lo_prio_ok") == n)
        check(f"mutex {mode}: kernel counted {n if inh else 0} priority inheritances", f.get("kernel_inheritances") == (n if inh else 0), f"kernel_inheritances={f.get('kernel_inheritances')}")
    for qn in a.queue:
        t = board.cmd("Q", qn, log=raw, timeout=60 + qn / 100); l = line(t, "#QUEUE"); say(l); f = num(l)
        check(f"queue {qn} messages: sent {qn}, received {qn}, no sequence error", f.get("finished") == 1 and f.get("sent") == qn and f.get("received") == qn and f.get("seq_errors") == 0)
        check(f"queue {qn} messages: kernel's own counts equal ours (sends = sent + full, receives = received + empty)",
              f.get("kernel_sent") == qn + f.get("full_hits", -1) and f.get("kernel_received") == qn + f.get("empty_hits", -1)
              and f.get("kernel_full_errors") == f.get("full_hits") and f.get("kernel_full_susp") == f.get("full_hits") and f.get("kernel_empty_susp") == f.get("empty_hits"),
              f"full={f.get('full_hits')} empty={f.get('empty_hits')}")
        check(f"queue {qn} messages: both the full and the empty path were taken", f.get("full_hits", 0) > 0 and f.get("empty_hits", 0) > 0)
t = board.cmd("W", log=raw, timeout=60)
bench = {}
for l in t.splitlines():
    if l.startswith("#BENCH"):
        say(l); m = re.match(r"#BENCH (\w+)", l); bench[m.group(1)] = num(l)
check("benchmarks: every pass saw the other thread run exactly once (err = 0)", all(v.get("err", 0) == 0 for v in bench.values() if "err" in v) and len(bench) >= 6)
t = board.cmd("M", log=raw)
for l in t.splitlines():
    if l.startswith("#MEM"): say(l)
used = {m.group(1): num(m.group(0)) for m in re.finditer(r"#MEM stack_(\w+) used=\d+ size=\d+", t)}
check("every thread stack and the interrupt stack keeps at least 32 bytes unused", all(v["size"] - v["used"] >= 32 for v in used.values()), json.dumps(used))
# clock window
pts = []; start = time.perf_counter()
if a.clock_seconds > 0:
    while time.perf_counter() - start < a.clock_seconds:
        board.s.reset_input_buffer(); t0 = time.perf_counter(); tt = board.cmd("T", timeout=2); t1 = time.perf_counter()
        m = re.search(r"#TICKS ms=(\d+) cyc=(\d+)", tt)
        if m: pts.append(((t0 + t1) / 2, int(m.group(1)), t1 - t0))
        time.sleep(3)
    nn = len(pts); T = [p[0] - pts[0][0] for p in pts]; B = [(p[1] - pts[0][1]) / 1000 for p in pts]
    mt, mb = sum(T) / nn, sum(B) / nn
    slope = sum((x - mt) * (y - mb) for x, y in zip(T, B)) / sum((x - mt) ** 2 for x in T)
    res = [y - (mb + slope * (x - mt)) for x, y in zip(T, B)]
    rms = (sum(r * r for r in res) / nn) ** 0.5
    d = dict(points=nn, window_s=round(T[-1], 1), slope=slope, error_percent=(slope - 1) * 100, tick_hz=1000 * slope, residual_rms_ms=rms * 1000,
             board_ticks=pts[-1][1] - pts[0][1], max_exchange_ms=max(p[2] for p in pts) * 1000)
    say("CLOCK " + json.dumps(d))
    check(f"clock window of {d['window_s']:.0f} s (at least 300) with a straight-line fit through {nn} points, residual under 5 ms", d["window_s"] >= 300 and rms < 0.005, f"tick {d['tick_hz']:.2f} Hz, board clock {d['error_percent']:+.3f} percent against the Mac")
say(f"RESULT {n_pass} of {n_all}")
