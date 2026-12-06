#!/usr/bin/env python3
"""Drive mruby/c on the LP-MSPM0L2228 over its serial port and compare it with the same VM built for the Mac.

  mrubyc_host.py run   <image.out> <mrubyc-ref> <mrb-dir> <log-prefix>    flash, start-up, tests, board checks, out of memory, speed
  mrubyc_host.py clock <seconds> <log-prefix>                              board clock against the Mac clock (line fit), no flashing

Every test group is one or more .mrb files (compiled by mrbc on the Mac). The board restarts before each group, the host sends the
bytecode into the board's RAM buffer, the board runs it as one task per file under the scheduler, and the host compares the printed
lines with `mrubyc-ref` (the same VM on the POSIX HAL) given the same files. Lines that start with `T:` carry a time measured on the
board and are checked or recorded, not compared. Run under `python3 tools/frl/lock.py exec --serial <probe serial> --` (three_runs.sh does).
"""
import csv, json, os, re, struct, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from console import Console

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DSFLASH = os.path.join(REPO, "mspm0l2228", "bench", "dsflash.sh"); DSREAD = os.path.join(REPO, "mspm0l2228", "bench", "dsread.sh")
MRBC = os.environ.get("MRBC", os.path.join(HERE, "..", "scratch", "mruby-build", "host", "bin", "mrbc"))
LCDM = 0x40071140
PINS = [[58, 57, 56, 55], [36, 37, 38, 18], [19, 20, 23, 39], [40, 41, 54, 53], [52, 51, 50, 49], [48, 47, 46, 45]]
DIGIT = [[7, 9, 8, 10], [0, 0, 0, 10], [3, 10, 0, 12], [1, 10, 0, 14], [4, 2, 0, 14], [5, 10, 1, 0], [7, 10, 0, 6], [0, 8, 0, 10], [7, 10, 0, 14], [5, 10, 0, 14], [0, 0, 0, 0]]

GROUPS = [
    ("t01_integer", ["t01_integer"]), ("t02_float", ["t02_float"]), ("t03_string", ["t03_string"]), ("t04_symbol", ["t04_symbol"]),
    ("t05_array", ["t05_array"]), ("t06_hash", ["t06_hash"]), ("t07_range_block", ["t07_range_block"]), ("t08_class", ["t08_class"]),
    ("t09_exception", ["t09_exception"]), ("t10_tasks", ["t10_tasks_a", "t10_tasks_b"]), ("t11_mutex", ["t11_mutex_a", "t11_mutex_b"]),
    ("t12_board", ["t12_board"]),
]
UNSUPPORTED = ["t01_integer", "t02_float", "t03_string", "t04_symbol", "t05_array", "t06_hash", "t07_range_block", "t08_class", "t09_exception"]
GROUPS_U = [("u_" + n, ["u_" + n]) for n in UNSUPPORTED]
D_RX = re.compile(rb"\x01D (-?\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)\n")
DKEYS = ["rc", "ms", "pool_total", "pool_used_end", "pool_free_end", "fragments", "pool_touched_bytes", "pool_peak_used", "stack_unused"]


def text(b):
    return b.decode("latin1").replace("\r\n", "\n")


def wait_ready(con, timeout=15):
    """Read the start-up: banner, \\x01S <ms>, the boot program's lines, \\x01Y. Returns a dict."""
    raw = con.until(b"\x01Y\n", timeout)
    s = re.search(rb"\x01S (\d+)\n", raw)
    return {"banner": text(raw.split(b"\x01S")[0]).strip(), "banner_ms": int(s.group(1)) if s else None,
            "boot_out": text(raw.split(b"\x01S")[1].split(b"\n", 1)[1].split(b"\x01D")[0]) if s else ""}


def restart(con):
    con.drain(0.3)
    t0 = time.monotonic()
    con.write("\x01R\n")
    try:
        r = wait_ready(con, 3)
    except TimeoutError:                          # the board may be in the middle of reading a program: fill the buffer, then ask again
        con.write(b"\x00" * 4200); con.drain(0.5); con.write("\x01R\n"); r = wait_ready(con, 10)
    r["wall_s"] = time.monotonic() - t0
    return r


def load(con, path):
    data = open(path, "rb").read()
    con.write("\x01T %d\n" % len(data))
    con.write(data)
    k = con.until(re.compile(rb"\x01K (-?\d+) (\d+)\n"), 10)
    m = re.search(rb"\x01K (-?\d+) (\d+)", k)
    assert int(m.group(1)) >= 0, "program buffer full: %s" % path
    return len(data)


def run_group(con, mrbs, timeout=60, reset=True):
    """Returns (text printed, D-record dict or None, abort message or None, bytes loaded)."""
    if reset: restart(con)
    n = sum(load(con, p) for p in mrbs)
    con.write("\x01G\n")
    end = time.monotonic() + timeout
    rx = re.compile(rb"\x01D (-?\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)\n|\x01A ([^\n]*)\n")
    got = con.until(rx, timeout)
    m = rx.search(got)
    out = text(got[:m.start()])
    if m.group(10) is not None:
        return out, None, m.group(10).decode("latin1"), n
    return out, dict(zip(DKEYS, map(int, m.groups()[:9]))), None, n


def ref_run(ref, mrbs):
    r = subprocess.run([ref] + mrbs, capture_output=True, text=True, timeout=60)
    return (r.stdout + r.stderr).replace("\r\n", "\n"), r.returncode


def split_t(out):
    keep, tl = [], []
    for ln in out.split("\n"):
        (tl if ln.startswith("T:") else keep).append(ln)
    return "\n".join(keep), tl


def read_lcd():
    r = subprocess.run(["bash", DSREAD, hex(LCDM), "16"], capture_output=True, text=True)
    words = [int(x, 16) for x in r.stdout.split()]
    assert len(words) == 16, "LCD read failed: " + r.stderr[-200:]
    mem = b"".join(struct.pack("<I", w) for w in words)
    out = ""
    for pos in PINS:
        nib = [((mem[p // 2] >> 4) if p % 2 else (mem[p // 2] & 0x0F)) for p in pos]
        m = [i for i, d in enumerate(DIGIT) if d == nib]
        out += (" " if m == [10] else str(m[0])) if m else "?"
    return out, ["%08x" % w for w in words]


def compile_src(src, path):
    open(path + ".rb", "w").write(src)
    r = subprocess.run([MRBC, "--remove-lv", "-o", path + ".mrb", path + ".rb"], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return path + ".mrb"


def main():
    import faulthandler; faulthandler.dump_traceback_later(int(os.environ.get("DUMP", "100000")), exit=True)
    if sys.argv[1] == "clock":
        return clock(int(sys.argv[2]), sys.argv[3])
    mode, image, ref, mdir, prefix = sys.argv[1:6]
    log = open(prefix + "-console.txt", "w")
    def P(*a):
        s = " ".join(str(x) for x in a); print(s); log.write(s + "\n"); log.flush()
    res = {"fail": []}
    con = Console()
    t0 = time.monotonic()
    if not os.environ.get("SKIP_FLASH"):
        r = subprocess.run(["bash", DSFLASH, image], capture_output=True, text=True)
        assert r.returncode == 0, "flash failed: " + r.stdout + r.stderr
    P("flashed in %.1f s" % (time.monotonic() - t0))
    con.drain(1.0)
    st = restart(con)
    P("banner:", st["banner"]); P("start-up: first output %d ms after SysTick started; reset to ready (boot program ended) %.3f s on the host; boot output: %r" % (st["banner_ms"], st["wall_s"], st["boot_out"]))
    res["startup"] = {"banner_ms": st["banner_ms"], "reset_to_ready_s": st["wall_s"]}
    # restart-to-first-byte time on the host, three times
    walls = []
    for _ in range(3):
        con.drain(0.2); con.write("\x01R\n"); t1 = time.monotonic(); con.until(b"mruby/c", 5); walls.append(time.monotonic() - t1); wait_ready(con)
    P("host-side reset to first banner byte (s):", " ".join("%.3f" % w for w in walls)); res["reset_to_banner_s"] = walls

    checks = {"pass": 0, "n": 0}
    def check(label, cond, detail=""):
        checks["n"] += 1; checks["pass"] += bool(cond)
        P("CHECK %-34s %s %s" % (label, "ok" if cond else "FAIL", detail))
        if not cond: res["fail"].append(label)

    check("boot program printed its lines", "boot: Ruby 4.0, mruby/c 4.0.0" in st["boot_out"] and "boot: millis=" in st["boot_out"], repr(st["boot_out"]))
    check("banner names the VM", "mruby/c 4.0.0" in st["banner"])

    # tests: board output against the Mac build of the same VM
    rows = []
    for name, files in GROUPS + GROUPS_U:
        paths = [os.path.join(mdir, f + ".mrb") for f in files]
        exp, exp_rc = ref_run(ref, paths)
        exp_cmp, exp_t = split_t(exp)
        out, d, abort, nbytes = run_group(con, paths, 60)
        got_cmp, got_t = split_t(out) if d else ("", [])
        same = d is not None and got_cmp == exp_cmp and d["rc"] == 0
        nl = len([l for l in exp_cmp.split("\n") if l])
        rows.append({"test": name, "bytecode_bytes": nbytes, "lines": nl, "status": "same" if same else "DIFF", "board_rc": d["rc"] if d else None, "ms": d["ms"] if d else None,
                     "pool_touched_bytes": d["pool_touched_bytes"] if d else None, "pool_peak_used": d["pool_peak_used"] if d else None,
                     "pool_free_end": d["pool_free_end"] if d else None, "stack_unused": d["stack_unused"] if d else None})
        P("TEST %-16s %4d B bytecode %3d lines  %s  rc %s  %s ms  pool touched %s  stack unused %s" % (name, nbytes, nl, "same" if same else "DIFF", d and d["rc"], d and d["ms"], d and d["pool_touched_bytes"], d and d["stack_unused"]))
        if not same:
            P("  board:", repr(out[:400]), abort or ""); P("  mac:  ", repr(exp[:400])); res["fail"].append(name)
        for tline in got_t: P("  ", tline)
        if name == "t12_board":
            sl = [l for l in got_t if l.startswith("T:sleep500")]
            ms = int(sl[0].split()[1]) if sl else -1
            check("sleep_ms(500) measured 497..560 ms", 497 <= ms <= 560, "%d ms" % ms)
    res["tests"] = rows
    res["tests_same"] = sum(r["status"] == "same" for r in rows); res["tests_n"] = len(rows)
    res["lines_same"] = sum(r["lines"] for r in rows if r["status"] == "same"); res["lines_n"] = sum(r["lines"] for r in rows)

    # the display, read back from LCD memory over the probe after tiny programs
    tmp = prefix + "-tmp"
    for v in (1234, 0, 50, 999999, 7):
        p = compile_src("LCD.show(%d)\n" % v, tmp)
        run_group(con, [p], 20)
        shown, words = read_lcd()
        check("LCD.show(%d) in LCD memory" % v, shown == ("%6d" % v), "decodes to %r words %s" % (shown, " ".join(words[:6])))
    for f in (tmp + ".rb", tmp + ".mrb"): os.path.exists(f) and os.remove(f)

    # program loaded over the serial port twice in a row without a restart is refused cleanly? (buffer reuse) -- run the built-in demo once
    con.write("\x01B 1\n"); got = con.until(D_RX, 30); check("built-in demo (flash) runs and ends", b"demo done" in got and re.search(rb"\x01D 0 ", got) is not None, repr(got[-60:]))

    # out of memory: the pool fills; the port restarts the chip and says so
    oom_p = os.path.join(mdir, "p03_out_of_memory.mrb")
    restart(con); load(con, oom_p); con.write("\x01G\n")
    try:
        got = con.until(re.compile(rb"\x01A ([^\n]*)\n|\x01D [^\n]*\n"), 40)
        m = re.search(rb"\x01A ([^\n]*)\n", got)
        msg = m.group(1).decode() if m else None
        P("OOM: output %r" % text(got)[-120:])
        check("out of memory ends the program with an abort", msg is not None, repr(msg))
        st2 = wait_ready(con, 10)
        check("board restarts and is ready again", "mruby/c" in st2["banner"])
    except TimeoutError as e:
        check("out of memory ends the program with an abort", False, str(e)[:150])
    res["oom_message"] = msg if 'msg' in dir() else None
    # still usable afterwards
    out, d, abort, _ = run_group(con, [os.path.join(mdir, "t01_integer.mrb")], 30)
    exp, _ = ref_run(ref, [os.path.join(mdir, "t01_integer.mrb")])
    check("t01 runs after the restart", d is not None and split_t(out)[0] == split_t(exp)[0])

    # speed
    if os.path.exists(os.path.join(mdir, "bench.mrb")) and not os.environ.get("NOBENCH"):
        out, d, abort, nb = run_group(con, [os.path.join(mdir, "bench.mrb")], 120)
        P("BENCH bytecode %d B; pool touched %s B" % (nb, d and d["pool_touched_bytes"]))
        bench = {}
        for ln in out.split("\n"):
            if ln.startswith("T:"):
                P("  " + ln); p = ln[2:].split()
                bench[p[0]] = {"ms": int(p[-1]), "answer": p[1] if len(p) == 3 else None}
        res["bench"] = bench; res["bench_pool_touched"] = d and d["pool_touched_bytes"]; res["bench_pool_peak"] = d and d["pool_peak_used"]
        exp, _ = ref_run(ref, [os.path.join(mdir, "bench.mrb")])
        ref_ans = {l[2:].split()[0]: l[2:].split()[1] for l in exp.split("\n") if l.startswith("T:") and len(l.split()) == 3}
        check("bench answers equal the Mac build's", all(bench[k]["answer"] == ref_ans.get(k) for k in bench if bench[k]["answer"]), json.dumps({k: (bench[k]["answer"], ref_ans.get(k)) for k in bench if bench[k]["answer"]}))
    restart(con)
    res["checks"] = (checks["pass"], checks["n"])
    json.dump(res, open(prefix + "-summary.json", "w"), indent=1)
    with open(prefix + "-tests.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys())); w.writeheader(); w.writerows(rows)
    ok = not res["fail"]
    P("SUMMARY tests %d/%d same (%d of %d lines)  checks %d/%d  PASS=%s" % (res["tests_same"], res["tests_n"], res["lines_same"], res["lines_n"], checks["pass"], checks["n"], ok))
    log.close(); sys.stdout.flush(); os._exit(0)


def clock(seconds, prefix):
    """Board clock against the Mac clock: a program prints Board.millis once a second; the host stamps each line; line fit."""
    con = Console()
    mdir = os.environ.get("MRB_DIR", "/tmp")
    p = compile_src("i = 0\nwhile i < %d\n  sleep_ms(1000)\n  puts 'T:tick ' + Board.millis.to_s\n  i += 1\nend\n" % (seconds + 5), prefix + "-clock")
    restart(con); load(con, p); con.write("\x01G\n")
    xs, ys = [], []
    t_start = time.monotonic()
    while time.monotonic() - t_start < seconds:
        got = con.until(re.compile(rb"T:tick (\d+)\n"), 5)
        t = time.monotonic(); m = re.search(rb"T:tick (\d+)\n", got)
        xs.append(t); ys.append(int(m.group(1)))
    n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs)   # board ms per Mac second
    span = xs[-1] - xs[0]
    out = {"samples": n, "window_s": span, "board_ms_per_mac_s": slope, "error_ppm": (slope / 1000.0 - 1) * 1e6}
    res_f = sum((y - (my + slope * (x - mx))) ** 2 for x, y in zip(xs, ys)) / n
    out["residual_rms_ms"] = res_f ** 0.5
    print(json.dumps(out)); open(prefix + "-clock.json", "w").write(json.dumps(out, indent=1))
    for f in (prefix + "-clock.rb", prefix + "-clock.mrb"): os.path.exists(f) and os.remove(f)
    con.until(D_RX, 20); con.write("\x01R\n"); time.sleep(0.5); os._exit(0)


if __name__ == "__main__":
    main()
