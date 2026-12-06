#!/usr/bin/env python3
"""FlashDB on the LP-EM-CC2340R5, driven from the Mac over the console. One run:
  python3 -I host/flashdb_test.py --run 1 [--cuts 50] [--rounds 12] [--log logs/flashdb-run1.log]
Needs the image flashed (bash build.sh; see README) and TI's OpenOCD (the chip reset is a nRST pulse through the probe).
Phases: A 500 keys, reset, read back; B overwrite until garbage collection has run at least 10 times, values checked every round;
C cut a write short by resetting the chip at random moments; D 2,000 time-series records, a time-range query, a reset, the query again;
E erase counts per sector. Prints one RESULT line per check and a SUMMARY line; exit status 0 only when every check passed."""
import argparse, json, random, re, sys, time
sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
from armink import Console, Ocd, kv

ap = argparse.ArgumentParser()
ap.add_argument("--run", type=int, default=1); ap.add_argument("--cuts", type=int, default=50)
ap.add_argument("--rounds", type=int, default=12); ap.add_argument("--keys", type=int, default=500)
ap.add_argument("--seed", type=int, default=None); ap.add_argument("--log", default=None)
ap.add_argument("--skip", default="", help="letters of phases to skip, e.g. C")
a = ap.parse_args()
seed = a.seed if a.seed is not None else int(time.time()) & 0xffffff
rnd = random.Random(seed)
logf = open(a.log, "w") if a.log else None
def out(s):
    print(s, flush=True)
    if logf: logf.write(s + "\n"); logf.flush()

c = Console(); o = Ocd(); time.sleep(1)
results = []; boots = []
def check(name, ok, detail=""):
    results.append((name, bool(ok))); out(f"RESULT {'PASS' if ok else 'FAIL'} {name} {detail}")
def reset_and_wait(timeout=20):
    c.buf = b""; o.reset(); m = c.wait(r"READY [^\n]*\n[\s\S]*letter:/\$ ", timeout)
    if not m: out("RESET no READY: " + repr(c.buf.decode("latin1")[-200:])); return None
    d = kv(re.search(r"READY[^\n]*", m.group(0)).group(0)); boots.append(d); c.sync(); return d
def run(cmdline, tag, timeout=60):
    m, t = c.cmd(cmdline, tag + r"[^\n]*\n", timeout)
    if not m: out(f"TIMEOUT {cmdline}: {t[-200:]!r}"); return {}
    line = re.search(tag + r"[^\n]*", t).group(0).strip(); out(line); return kv(line)

out(f"RUN {a.run} seed={seed} keys={a.keys} cuts={a.cuts} rounds={a.rounds} started {time.strftime('%Y-%m-%d %H:%M:%S')}")
b = reset_and_wait(); out(f"BOOT {b}")
info = run("info", "INFO flash"); out(c.buf.decode("latin1").split("INFO armink")[1].split("\n")[0] if "INFO armink" in c.buf.decode("latin1") else "")

if "A" not in a.skip:
    out("== Phase A: write keys, reset the chip, read them all back")
    run("kvwipe", "KVOPEN"); run("tswipe", "TSOPEN")
    f = run(f"kvfill {a.keys} 1", "KVFILL", 300)
    check("A1 write keys", f.get("errors") == 0 and f.get("n") == a.keys, f"n={f.get('n')} median_us={f.get('median_us')} mean_us={f.get('mean_us')} max_us={f.get('max_us')}")
    b = reset_and_wait(); out(f"BOOT after reset {b}")
    k = run(f"kvcheck {a.keys} 1", "KVCHECK", 300)
    check("A2 read back after reset", k.get("ok") == a.keys and k.get("bad") == 0 and k.get("missing") == 0, f"ok={k.get('ok')} median_read_us={k.get('median_read_us')} init_us_after_reset={b.get('kv_init_us') if b else None}")

if "B" not in a.skip:
    out("== Phase B: overwrite every key until garbage collection has run at least 10 times")
    ch = run(f"kvchurn {a.keys} {a.rounds} 100", "KVCHURN", 1800)
    check("B1 gc runs >= 10", ch.get("gc_runs", 0) >= 10, f"gc_runs={ch.get('gc_runs')} sectors_erased={ch.get('sectors_erased')} gc_pause_median_us={ch.get('gc_pause_median_us')} gc_pause_max_us={ch.get('gc_pause_max_us')}")
    check("B2 every value right through every round", ch.get("errors_or_bad") == 0, f"rounds={ch.get('rounds')} sets={ch.get('sets')} mean_set_us={ch.get('mean_set_us')}")
    k = run(f"kvcheck {a.keys} {100 + a.rounds - 1}", "KVCHECK", 300)
    check("B3 final read back", k.get("ok") == a.keys, f"ok={k.get('ok')}")
    m, t = c.cmd("erases", r"ERASES_END[^\n]*\n", 20)
    sec = [(int(x, 16), int(y)) for x, y in re.findall(r"^E ([0-9a-f]+) (\d+)", t, re.M)]
    kvc = [n for ad, n in sec if ad < 0x60000]; tsc = [n for ad, n in sec if ad >= 0x60000]
    out(f"ERASECOUNT kv min={min(kvc)} max={max(kvc)} sum={sum(kvc)} sectors={len(kvc)} per_sector={kvc}")
    out(f"ERASECOUNT ts per_sector_sum={sum(tsc)}")

if "C" not in a.skip:
    out("== Phase C: cut a write short by resetting at random moments")
    run("kvwipe", "KVOPEN")
    clean = 0; bad_cases = []; delays = []; gcs = 0; flash_frac = []
    for i in range(a.cuts):
        m, _t = c.cmd("kvloop", r"LOOP start seq=(\d+)\r?\n", 10)
        if not m: out(f"cut {i}: loop did not start: {c.buf[-100:]!r}"); bad_cases.append(i); reset_and_wait(); continue
        d = rnd.uniform(0.03, 2.5); delays.append(d); t0 = time.time()
        while time.time() - t0 < d: c.read_some(0.01)
        o.reset()
        # the last progress line before the cut: time, erases, flash time since boot
        ls = re.findall(r"L (\d+) (\d+) (\d+) (\d+) (\d+)", c.buf.decode("latin1"))
        if ls and int(ls[-1][1]) > 0:
            seq, tus, er, pus, eus = map(int, ls[-1]); gcs += er; flash_frac.append((pus + eus) / tus)
        b = reset_and_wait()
        if not b: bad_cases.append(i); continue
        v = run("kvverify", "KVVERIFY", 60)
        ok = b.get("kv_rc") == 0 and v.get("ok") == 1
        clean += ok
        if not ok: bad_cases.append(i); out(f"cut {i}: NOT CLEAN boot={b} verify={v}")
        else: out(f"cut {i}: delay={d:.2f}s clean init_us={b.get('kv_init_us')} max_seq={v.get('max_seq')} ctr={v.get('ctr')} records={v.get('records')}")
    ff = sum(flash_frac) / len(flash_frac) if flash_frac else 0
    check(f"C1 {a.cuts} cuts open clean with only the last write allowed to be missing", clean == a.cuts, f"clean={clean}/{a.cuts} bad={bad_cases} delay_s min={min(delays):.2f} max={max(delays):.2f} erases_seen={gcs} share_of_loop_time_in_flash_calls={ff:.2f}")
    inits = [x.get("kv_init_us", 0) for x in boots[-a.cuts:]]
    out(f"CUTINIT kv_init_us min={min(inits)} median={sorted(inits)[len(inits)//2]} max={max(inits)}")

if "D" not in a.skip:
    out("== Phase D: time-series records")
    run("tswipe", "TSOPEN")
    f = run("tsfill 2000", "TSFILL", 300)
    check("D1 append 2000 records", f.get("errors") == 0 and f.get("last_ts") == 20000, f"mean_us={f.get('mean_us')} max_us={f.get('max_us')} total_us={f.get('total_us')} erases={f.get('erases')}")
    q = run("tsquery 0 100000", "TSQUERY", 120)
    # The time-series partition is a ring: when it is full FlashDB erases the oldest sector and drops its records. How many records fit
    # depends on the write granularity (at 64 bits each index entry takes more bytes than at 8 bits), so the check is not "2000 present"
    # but: what is present is the newest unbroken run ending at the last timestamp, every record reads right, and records are missing
    # only if a sector erase happened during the fill (D1's erase count).
    n, first, last = q.get("count", -1), q.get("first", 0), q.get("last", 0)
    ring_ok = (n == q.get("iter_n") and last == 20000 and n == (last - first) // 10 + 1 and (n == 2000 or f.get("erases", 0) >= 1))
    check("D2 whole range: newest unbroken run, all records right", ring_ok and q.get("bad") == 0 and q.get("order_bad") == 0,
          f"present={n} dropped_oldest={2000 - n} first_ts={first} last_ts={last} sector_erases_in_fill={f.get('erases')} count_us={q.get('count_us')} iter_us={q.get('iter_us')}")
    q = run("tsquery 5000 12000", "TSQUERY", 120)
    check("D3 time range 5000..12000 (expect 701)", q.get("count") == 701 and q.get("iter_n") == 701 and q.get("bad") == 0 and q.get("first") == 5000 and q.get("last") == 12000, f"count_us={q.get('count_us')} iter_us={q.get('iter_us')}")
    b = reset_and_wait(); out(f"BOOT after reset {b}")
    q = run("tsquery 5000 12000", "TSQUERY", 120)
    check("D4 same range after a reset", q.get("count") == 701 and q.get("bad") == 0 and b and b.get("ts_last") == 20000, f"ts_init_us={b.get('ts_init_us') if b else None}")

out(f"CONSOLE input repeats (characters lost before the shell echoed them): {c.lost} {c.lost_log}")
passed = sum(1 for _, ok in results if ok)
out(f"SUMMARY run={a.run} seed={seed} passed={passed}/{len(results)} " + " ".join(f"{n.split()[0]}={'ok' if ok else 'FAIL'}" for n, ok in results))
o.close(); c.close()
sys.exit(0 if passed == len(results) else 1)
