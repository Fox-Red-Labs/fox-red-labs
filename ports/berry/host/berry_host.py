#!/usr/bin/env python3
"""Drive Berry on the LP-MSPM0L2228 over its serial port and compare it with Berry built from the same source on the Mac.

  berry_host.py run <image.out> <berry-ref> <berry-source-dir> <log-prefix>

Flashes the image (DSLite), then: (1) prompt checks, typed one line at a time at the prompt, the printed answers compared with
the Mac interpreter given the same lines on its standard input; (2) board checks (LCD memory read back over the probe, LED pins,
millis, timed fib(20) and loop); (3) an out-of-memory script that must end in an error with the prompt still alive; (4) Berry's own
tests/*.be streamed to the board one at a time, each run in a fresh VM, output and pass/fail compared with `berry tests/x.be` on the Mac.
Run it under `python3 tools/frl/lock.py exec --serial <probe serial> --` (host/three_runs.sh does).
"""
import csv, json, os, re, struct, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from console import Console

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DSFLASH = os.path.join(REPO, "mspm0l2228", "bench", "dsflash.sh"); DSREAD = os.path.join(REPO, "mspm0l2228", "bench", "dsread.sh")
LCDM = 0x40071140
PINS = [[58, 57, 56, 55], [36, 37, 38, 18], [19, 20, 23, 39], [40, 41, 54, 53], [52, 51, 50, 49], [48, 47, 46, 45]]
DIGIT = [[7, 9, 8, 10], [0, 0, 0, 10], [3, 10, 0, 12], [1, 10, 0, 14], [4, 2, 0, 14], [5, 10, 1, 0], [7, 10, 0, 6], [0, 8, 0, 10], [7, 10, 0, 14], [5, 10, 0, 14], [0, 0, 0, 0]]

# Prompt checks: (name, [lines], timed). `timed` checks print a number measured on the board and run on the board only.
CHECKS = [
    ("int_arith", ["1+2", "7*6-2", "100/7", "100%7", "-5+3"], 0),
    ("int_64bit", ["123456789*1000", "1<<40", "0xFF & 0x0F", "5 | 2", "7 ^ 2"], 0),
    ("real_arith", ["10/4.0", "3.5*2", "1.0/3", "real(7)/2"], 0),
    ("math_mod", ["import math", "math.sqrt(144)", "math.floor(2.7)", "math.pi", "math.abs(-4)"], 0),
    ("strings", ['"abc"+"def"', 'size("hello")', '"hello"[1..3]', '"a,b,c"', 'str(3.5)', 'str(42)+"!"', '"x"*3'], 0),
    ("string_mod", ["import string", 'string.format("%d-%s-%.2f", 5, "x", 2.5)', 'string.split("a,b,c", ",")', 'string.find("hello", "ll")',
                    'string.toupper("abc")', 'string.replace("a-b-c", "-", "+")'], 0),
    ("lists", ["var l = [3, 1, 2]", "l.push(9)", "l", "l.size()", "l.reverse()", "l[0]", "l.pop()", "l.find(1)", "l.insert(1, 7)", "l", "l.remove(0)", "l", "l+[5,6]"], 0),
    ("maps", ["var m = {'a': 1, 'b': 2}", "m['c'] = 3", "m.size()", "m.contains('a')", "m.find('z', 99)", "m.remove('a')", "m.size()", "m['b']"], 0),
    ("ranges_loops", ["var s = 0", "for i : 1..10 s += i end", "s", "var k = 0 while k < 5 k += 1 end k", "var t = [] for x : [1,2,3] t.push(x*x) end t"], 0),
    ("closures", ["def counter() var n = 0 return def () n += 1 return n end end", "var c = counter()", "c()", "c()", "var d = counter()", "d()", "c()"], 0),
    ("lambda", ["var sq = / x -> x*x", "sq(12)", "def compose(f, g) return / x -> f(g(x)) end", "compose(sq, / x -> x+1)(4)"], 0),
    ("classes", ["class Pt var x, y def init(a, b) self.x = a self.y = b end def sum() return self.x + self.y end end", "var p = Pt(3, 4)", "p.sum()", "p.x", "isinstance(p, Pt)", "classname(p)"], 0),
    ("inherit", ["class A def hi() return 'A' end end", "class B : A def hi() return 'B' + super(self).hi() end end", "B().hi()", "A().hi()"], 0),
    ("overload", ["class V var n def init(n) self.n = n end def +(o) return V(self.n + o.n) end def tostring() return 'V' + str(self.n) end end", "str(V(2) + V(5))"], 0),
    ("exceptions", ['try raise "my_error", "boom" except "my_error" as e, m print(e, m) end', 'try 1/0 except .. as e, m print(e, m) end', 'try [1][5] except .. as e, m print(e) end',
                    'def f() raise "deep_error", "inner" end', 'try f() except "deep_error" as e, m print(e, m) end', 'raise "last_error", "uncaught"', "1+1"], 0),
    ("recursion", ["def fib(n) return n < 2 ? n : fib(n-1) + fib(n-2) end", "fib(10)", "def fact(n) return n <= 1 ? 1 : n * fact(n-1) end", "fact(15)"], 0),
    ("json_mod", ["import json", 'json.dump({"a": [1, 2, 3]})', 'json.load("[1, 2, {\\"k\\": true}]")'], 0),
    ("multiline", ["def f(x)", "  if x > 3", "    return 'big'", "  end", "  return 'small'", "end", "f(5)", "f(1)"], 0),
]
TIMED = [
    ("fib20", ["import board", "var t0 = board.millis()", "var r = fib(20)", "print('fib20', r, board.millis() - t0)"], r"fib20 6765 (\d+)"),
    ("fib23", ["var t3 = board.millis()", "var r3 = fib(23)", "print('fib23', r3, board.millis() - t3)"], r"fib23 28657 (\d+)"),
    ("fib25", ["var t4 = board.millis()", "var r4 = fib(25)", "print('fib25', r4, board.millis() - t4)"], r"fib25 75025 (\d+)"),
    ("loop100k", ["var t1 = board.millis()", "var acc = 0", "for i : 0..99999 acc += i end", "print('loop100k', acc, board.millis() - t1)"], r"loop100k 4999950000 (\d+)"),
    ("empty_loop100k", ["var t2 = board.millis()", "for i : 0..99999 end", "print('emptyloop', board.millis() - t2)"], r"emptyloop (\d+)"),
]


def norm(b):
    return b.decode("latin1").replace("\r\n", "\n").replace("\x08 \x08", "")


def type_line(con, line, timeout=60):
    """Type one line; returns the text the board printed for it (echo removed) and the prompt that came back."""
    con.write(line + "\r")
    got = con.until(re.compile(rb"\r\n>>? $"), timeout)
    text = norm(got)
    assert text.startswith(line + "\n"), "echo mismatch: sent %r got %r" % (line, text[:80])
    body = text[len(line) + 1:]
    prompt = ">>" if body.endswith(">> ") else ">"
    body = body[:-(len(prompt) + 1)]
    return body, prompt


def run_lines(con, lines):
    out = ""
    for ln in lines:
        body, _ = type_line(con, ln)
        out += body
    return out


def mac_expected(ref, groups):
    """Feed the same lines to the Mac interpreter, one marker line after each group; returns {name: text}."""
    src = ""
    for name, lines in groups:
        src += "\n".join(lines) + "\nprint('@@%s')\n" % name
    r = subprocess.run([ref], input=src, capture_output=True, text=True)
    text = r.stdout + r.stderr
    # skip the banner (two lines), then split on markers
    text = text.split("\n", 2)[2]
    res = {}
    for part in re.split(r"@@(\w+)\n", text)[0:]:
        pass
    pieces = re.split(r"@@(\w+)\n", text)
    for i in range(0, len(pieces) - 1, 2):
        res[pieces[i + 1]] = pieces[i]
    return res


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


def heap_report(con):
    con.write("\x01H\r")
    t = con.until(re.compile(rb"\x01H (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)\r\n"), 10)
    con.until(b"> ", 5)
    m = re.search(rb"\x01H (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)", t)
    k = ["total", "used", "free", "largest", "min_free", "failed_allocs", "stack_unused", "last_fail_size"]
    return dict(zip(k, map(int, m.groups())))


def stream_test(con, name, src, timeout=90):
    """Run one script through the board's streaming loader. Returns (output text, rc, ms)."""
    data = src
    con.write("\x01L%d uart:%s\r" % (len(data), name))
    pos = 0; out = b""; end = time.monotonic() + timeout
    while True:
        if time.monotonic() > end:
            raise TimeoutError("test %s: no end marker; got %r" % (name, (out + con.buf)[-200:]))
        con._fill(0.2)
        while True:
            m = re.search(rb"\x12(\d+)\n", con.buf)
            d = re.search(rb"\x01D (-?\d+) (\d+)\r\n", con.buf)
            if m and (not d or m.start() < d.start()):
                out += con.buf[:m.start()]; con.buf = con.buf[m.end():]
                n = int(m.group(1)); con.write(data[pos:pos + n]); pos += n
                continue
            if d:
                out += con.buf[:d.start()]; con.buf = con.buf[d.end():]
                con.until(b"> ", 10)
                return norm(out).replace("uart:", ""), int(d.group(1)), int(d.group(2))
            break


def main():
    import faulthandler; faulthandler.dump_traceback_later(int(os.environ.get("DUMP", "100000")), exit=True)
    mode, image, ref, srcdir, prefix = sys.argv[1:6]
    log = open(prefix + "-console.txt", "w")
    def P(*a):
        s = " ".join(str(x) for x in a); print(s); log.write(s + "\n"); log.flush()
    res = {"checks": {}, "fail": []}
    con = Console()
    t0 = time.monotonic()
    if not os.environ.get("SKIP_FLASH"):
        r = subprocess.run(["bash", DSFLASH, image], capture_output=True, text=True)
        assert r.returncode == 0, "flash failed: " + r.stdout + r.stderr
    else:
        con.write("\x01H\r")
    P("flashed in %.1f s" % (time.monotonic() - t0))
    banner = con.until(re.compile(rb"\x01H [^\n]*\n"), 15)
    con.until(b"> ", 5)
    P("banner:", norm(banner).strip().replace("\x01", "^A"))
    start_heap = heap_report(con); P("heap after start:", json.dumps(start_heap))

    # (1) prompt checks
    exp = mac_expected(ref, [(n, l) for n, l, _ in CHECKS])
    npass = 0
    for name, lines, _ in CHECKS:
        got = run_lines(con, lines)
        ok = got == exp.get(name)
        npass += ok
        P("CHECK %-14s %s" % (name, "ok" if ok else "DIFF"))
        if not ok:
            P("  board:", repr(got)); P("  mac:  ", repr(exp.get(name))); res["fail"].append(name)
    res["prompt_checks"] = (npass, len(CHECKS))

    # (2) timed checks (board only) and the board module
    timing = {}
    for name, lines, rx in TIMED:
        out = run_lines(con, lines)
        m = re.search(rx, out)
        P("TIMED %-14s %s" % (name, out.strip().replace("\n", " | ")))
        if m:
            timing[name] = int(m.group(1))
        else:
            res["fail"].append(name)
    res["timing_ms"] = timing
    bnpass = 0; bn = 0
    def bcheck(label, cond, detail=""):
        nonlocal bnpass, bn
        bn += 1; bnpass += bool(cond)
        P("BOARD %-26s %s %s" % (label, "ok" if cond else "FAIL", detail))
        if not cond: res["fail"].append(label)
    for v in (1234, 0, 50, 999999, 7):
        type_line(con, "board.lcd(%d)" % v)
        shown, words = read_lcd()
        bcheck("lcd(%d) memory" % v, shown == ("%6d" % v), "decodes to %r words %s" % (shown, " ".join(words[:6])))
    out, _ = type_line(con, "board.lcd(1000000)"); bcheck("lcd out of range raises", "value_error" in out, repr(out[:60]))
    out, _ = type_line(con, "board.led(1, true)"); bcheck("led(1,true) reads 1", out.strip() == "1", repr(out))
    out, _ = type_line(con, "board.pin(1)"); bcheck("pin(1) reads 1", out.strip() == "1", repr(out))
    out, _ = type_line(con, "board.led(1, false)"); bcheck("led(1,false) reads 0", out.strip() == "0", repr(out))
    out, _ = type_line(con, "board.led(2, true)"); out2, _ = type_line(con, "board.pin(2)"); bcheck("led(2) set and read back", out.strip() == "1" and out2.strip() == "1")
    type_line(con, "board.led(2, false)")
    out, _ = type_line(con, "board.led(3)"); bcheck("led(3) raises", "value_error" in out, repr(out[:60]))
    a, _ = type_line(con, "board.millis()"); time.sleep(0.5); b, _ = type_line(con, "board.millis()")
    bcheck("millis advances", 400 <= int(b) - int(a) <= 700, "%d -> %d" % (int(a), int(b)))
    type_line(con, "board.lcd(0)")
    res["board_checks"] = (bnpass, bn)

    # (4) Berry's own tests
    tdir = os.path.join(srcdir, "tests")
    names = sorted(f for f in os.listdir(tdir) if f.endswith(".be"))
    if os.environ.get("ONLY"): names = os.environ["ONLY"].split(",")
    rows = []
    for name in names:
        src = open(os.path.join(tdir, name), "rb").read()
        mac = subprocess.run([ref, "tests/" + name], cwd=srcdir, capture_output=True, text=True, timeout=120)
        mac_out = (mac.stdout + mac.stderr); mac_rc = mac.returncode
        uses = [k for k in ("import os", "import time", "import solidify", "open(", "import sys", "load(", "compile(") if k.encode() in src]
        try:
            con.write("\x01R\r"); con.until(re.compile(rb"\x01H [^\n]*\n"), 15); con.until(b"> ", 5)   # restart: a clean heap for each test
            out, rc, ms = stream_test(con, "tests/" + name, src)
            err = ""
        except Exception as e:
            out, rc, ms, err = "", -9, 0, str(e)[:120]
        mac_n = mac_out.replace("\r\n", "\n")
        same_out = (out == mac_n); same_rc = ((rc == 0) == (mac_rc == 0))
        if err: status = "error"
        elif same_out and same_rc: status = "same"
        elif same_rc and rc == 0: status = "pass_output_differs"
        elif rc == 2: status = "out_of_memory"
        elif "import_error" in out and mac_rc == 0: status = "module_missing"
        else: status = "differs"
        hp = heap_report(con) if status != "error" else {}
        rows.append({"test": name, "bytes": len(src), "status": status, "board_rc": rc, "mac_rc": mac_rc, "board_ms": ms, "uses": " ".join(uses),
                     "used_after": hp.get("used"), "min_free": hp.get("min_free"), "stack_unused": hp.get("stack_unused")})
        P("TEST %-26s %5d B  %-20s board rc %2d  mac rc %2d  %6d ms  %s" % (name, len(src), status, rc, mac_rc, ms, ("uses: " + " ".join(uses)) if uses else ""))
        if status not in ("same",):
            P("   board out:", repr(out[:300])); P("   mac out:  ", repr(mac_n[:300])); P("   err:", err)
    # (4) out of memory, last: the heap is left worn afterwards
    after_oom = []
    type_line(con, "var big = []")
    body, _ = type_line(con, "while true big.push('item' + str(big.size())) end", 60)
    P("OOM output:", repr(body[:200]))
    oom_error = bool(re.search(r"error|memory", body))
    body2, _ = type_line(con, "1+1"); alive = body2.strip() == "2"
    h = heap_report(con)
    bcheck("out of memory ends in an error", oom_error, repr(body[:80]))
    bcheck("prompt alive after it", alive, repr(body2))
    P("heap after OOM:", json.dumps(h))
    body3, _ = type_line(con, "big = nil"); body4, _ = type_line(con, "import gc"); body5, _ = type_line(con, "gc.collect()")
    h2 = heap_report(con); P("heap after freeing and gc:", json.dumps(h2))
    res["oom"] = {"error": oom_error, "alive": alive, "heap_after": h, "heap_after_free": h2}
    res["board_checks"] = (bnpass, bn)

    res["tests"] = rows
    res["final_heap"] = heap_report(con)
    with open(prefix + "-tests.csv", "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys())); w.writeheader(); w.writerows(rows)
    json.dump(res, open(prefix + "-summary.json", "w"), indent=1)
    cnt = {}
    for r_ in rows: cnt[r_["status"]] = cnt.get(r_["status"], 0) + 1
    P("SUMMARY prompt_checks %d/%d board_checks %d/%d tests %s timing %s" % (res["prompt_checks"] + res["board_checks"] + (json.dumps(cnt), json.dumps(timing))))
    P("PASS=%s" % (res["prompt_checks"][0] == res["prompt_checks"][1] and res["board_checks"][0] == res["board_checks"][1] and not [r_ for r_ in rows if r_["status"] == "error"]))
    log.close(); sys.stdout.flush(); os._exit(0)


if __name__ == "__main__":
    main()
