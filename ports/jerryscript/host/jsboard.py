#!/usr/bin/env python3
"""Drive the JerryScript prompt on the LP-MSPM33C321A from the Mac. The serial port stays open for the whole run.
  python3 ports/jerryscript/host/jsboard.py PORT tests   [--log FILE] [--out DIR]   run tests/*.js over the prompt, compare with tests/*.expected
  python3 ports/jerryscript/host/jsboard.py PORT bench   [--runs 3] [--log FILE]    reset, run scripts/bench.js, parse BENCH lines
  python3 ports/jerryscript/host/jsboard.py PORT repl    [--log FILE]               a few typed-line checks
  python3 ports/jerryscript/host/jsboard.py PORT oom     [--log FILE]               exhaust the heap; expect FATAL, a reset and the prompt back
  python3 ports/jerryscript/host/jsboard.py PORT ctrlc   [--log FILE]               Ctrl-C (0x03) stops running scripts and returns to the prompt
PORT is the probe's first serial port: /dev/cu.usbmodem<probe serial>1. Needs pyserial."""
import argparse, glob, os, re, statistics, sys, time
import serial

HERE = os.path.dirname(os.path.abspath(__file__)); PORTDIR = os.path.dirname(HERE)
log = None
HEAP = 163832   # engine heap size the image reports: 163832 on the M33 build (160 kB), 81912 on the G3519 build (80 kB); set with --heap
def out(s):
    print(s, flush=True)
    if log: log.write(s + "\n"); log.flush()

class Js:
    def __init__(self, port):
        self.s = serial.Serial(port, 115200, timeout=0.1)
    def read_until(self, pat, limit=60.0):
        buf = b""; t0 = time.time()
        while time.time() - t0 < limit:
            buf += self.s.read(4096)
            if buf.endswith(pat): return buf.decode("latin1")
        return buf.decode("latin1") + "<<TIMEOUT>>"
    def sync(self):
        self.s.write(b"\x03\r")
        return self.read_until(b"\r\njs> ", 3)
    def line(self, text, limit=30.0):
        self.s.reset_input_buffer()
        self.s.write(text.encode() + b"\r")
        r = self.read_until(b"\r\njs> ", limit)
        r = r.replace("\r\n", "\n")
        if r.startswith(text): r = r[len(text):]
        return r.rsplit("\njs> ", 1)[0].strip("\n")
    def paste(self, text, limit=120.0):
        """Run a whole script in paste mode. Returns the output without the trailing 'ok' line."""
        self.s.reset_input_buffer()
        data = b"\x05" + text.replace("\r", "").encode() + b"\x04"
        for i in range(0, len(data), 64):
            self.s.write(data[i:i + 64]); time.sleep(0.02)
        r = self.read_until(b"\r\njs> ", limit).replace("\r\n", "\n")
        return r[:-4] if r.endswith("js> ") else r
    def reset(self):
        self.s.reset_input_buffer()
        self.s.write(b"reset()\r")
        return self.read_until(b"\r\njs> ", 10)

def cmd_tests(js, outdir):
    n = ok = 0
    boot = js.reset(); out("boot: " + repr(boot.replace("\r\n", "|")))
    js.sync()
    for t in sorted(glob.glob(os.path.join(PORTDIR, "tests", "*.js"))):
        name = os.path.basename(t)[:-3]
        want = open(t[:-3] + ".expected").read()
        got = js.paste(open(t).read())
        # a script that ends in an exception prints 'Uncaught ...' and no 'ok'; a clean one ends with 'ok'
        if got.endswith("ok\n"): got = got[:-3]
        if outdir:
            os.makedirs(outdir, exist_ok=True); open(os.path.join(outdir, name + ".board.out"), "w").write(got)
        good = got == want
        n += 1; ok += good
        out("%s %s" % ("PASS" if good else "FAIL", name))
        if not good:
            import difflib
            for l in list(difflib.unified_diff(want.splitlines(), got.splitlines(), "expected", "board", lineterm=""))[:12]: out("   " + l)
        js.sync()
    out("board tests: %d of %d passed" % (ok, n))
    return ok == n

def cmd_peaks(js):
    """Heap after boot, then per test from a fresh reset: bytes in use and peak bytes in use once the script has finished."""
    js.reset(); js.sync(); out("after boot (in use, peak, size): " + js.line("heap().join(' ')"))
    for t in sorted(glob.glob(os.path.join(PORTDIR, "tests", "*.js"))):
        js.reset(); js.sync(); js.paste(open(t).read()); js.sync()
        out("%s (in use, peak, size): %s" % (os.path.basename(t)[:-3], js.line("heap().join(' ')")))

def cmd_repl(js):
    n = ok = 0
    def t(name, text, expect, contains=False):
        nonlocal n, ok
        r = js.line(text); good = (expect in r) if contains else (r == expect)
        n += 1; ok += good; out("%s %s | %s -> %r" % ("PASS" if good else "FAIL", name, text, r))
    boot = js.reset(); out("boot: " + repr(boot.replace("\r\n", "|")))
    n += 1; good = "JerryScript 3.0.0" in boot; ok += good; out("%s banner" % ("PASS" if good else "FAIL"))
    js.sync()
    t("expression", "1 + 2", "3")
    t("float", "1 / 3", "0.3333333333333333")
    t("statement", "var x = 41", "")
    t("global kept", "x + 1", "42")
    t("function def", "function sq(n) { return n * n }", "")
    t("call", "sq(12)", "144")
    t("string", "'abc'.toUpperCase()", "ABC")
    t("syntax error", "x = = 1", "Uncaught SyntaxError", contains=True)
    t("runtime error", "nope.x", "Uncaught ReferenceError", contains=True)
    t("recovers", "x + 2", "43")
    t("array", "[1,2,3].map(function (v) { return v * 2 }).join('-')", "2-4-6")
    t("heap", "heap()[2]", str(HEAP))
    t("cycles", "cycles() > 0", "true")
    t("backspace", "1 + 5\x7f9", "\n10", contains=True)
    out("repl checks: %d of %d passed" % (ok, n))
    return ok == n

OOM_SCRIPT = """var keep = [], i = 0;
for (;;) { keep.push({ id: i, pad: [i, i, i, i] }); i++; if (i % 500 == 0) print("alloc", i, heap()[0]); }
"""
def cmd_oom(js):
    """A script that allocates until the engine runs out of heap. Good: FATAL message, the chip resets, the banner and prompt return."""
    js.reset(); js.sync()
    o = js.paste(OOM_SCRIPT, 120)
    out(o if len(o) < 600 else o[:200] + " ... " + o[-400:])
    marks = re.findall(r"alloc (\d+) (\d+)", o)
    last = marks[-1] if marks else None
    fatal = re.search(r"FATAL (\d+)", o)
    banner = "JerryScript 3.0.0" in o
    out("last progress line: objects=%s heap_in_use=%s" % (last if last else ("?", "?")))
    out("%s FATAL message printed (code %s)" % ("PASS" if fatal else "FAIL", fatal.group(1) if fatal else "-"))
    out("%s chip reset and banner printed" % ("PASS" if banner else "FAIL"))
    js.sync()
    good = js.line("1 + 2") == "3"
    out("%s prompt answers after the reset: 1 + 2 -> 3" % ("PASS" if good else "FAIL"))
    h = js.line("heap().join(' ')"); out("heap after reset (in use, peak, size): " + h)
    ok = bool(fatal) and banner and good
    out("oom check: %s" % ("passed" if ok else "FAILED"))
    return ok

def cmd_ctrlc(js):
    """Ctrl-C (0x03) while a script runs: the script stops with 'Uncaught ... aborted' and the prompt returns; globals survive; the engine still works."""
    n = ok = 0
    def check(name, good, detail=""):
        nonlocal n, ok
        n += 1; ok += bool(good); out("%s %s %s" % ("PASS" if good else "FAIL", name, detail))
    js.reset(); js.sync()
    # 1: an endless loop typed as a line
    js.s.reset_input_buffer(); js.s.write(b"var n = 0; while (true) { n++ }\r"); time.sleep(0.5)
    t0 = time.time(); js.s.write(b"\x03"); r = js.read_until(b"\r\njs> ", 5); dt = time.time() - t0
    check("endless loop stops", "js> " in r and "TIMEOUT" not in r, "in %.2f s: %r" % (dt, r.replace("\r\n", "|")))
    check("message names the stop", "aborted" in r.lower() or "interrupt" in r.lower(), "")
    check("prompt works after", js.line("6 * 7") == "42")
    check("globals kept", int(js.line("n > 0 ? 1 : 0")) == 1)
    # 2: a long script in paste mode, with calls inside the loop. (A recursion with no loop at all has no backward jump, so it is not checked: the VM only polls on backward jumps and caught exceptions.)
    js.s.reset_input_buffer()
    data = b"\x05function g(k) { var s = 0; for (var i = 0; i < k; i++) s += i; return s }\nprint('start'); while (true) { g(1000) } print('never');\x04"
    js.s.write(data); time.sleep(1.5)
    t0 = time.time(); js.s.write(b"\x03"); r = js.read_until(b"\r\njs> ", 5); dt = time.time() - t0
    check("paste-mode loop with calls stops", "js> " in r and "never" not in r and "TIMEOUT" not in r, "in %.2f s: %r" % (dt, r.replace("\r\n", "|")))
    # 3: a loop that waits inside a native call is not the VM, so skip. A script that catches the error cannot swallow the stop
    js.s.reset_input_buffer()
    js.s.write(b"var c = 0; while (true) { try { c++ } catch (e) { } }\r"); time.sleep(0.5)
    js.s.write(b"\x03"); r = js.read_until(b"\r\njs> ", 5)
    check("loop with try/catch stops", "js> " in r and "TIMEOUT" not in r, repr(r.replace("\r\n", "|")))
    # 4: a Ctrl-C with nothing running still clears a typed line
    js.s.reset_input_buffer(); js.s.write(b"abc\x03"); time.sleep(0.2); js.s.write(b"7\r")
    r = js.read_until(b"\r\njs> ", 5)
    check("idle Ctrl-C clears the typed line", "7" in r and "ReferenceError" not in r, repr(r.replace("\r\n", "|")))
    # 5: a script that finishes by itself is not hurt by an earlier Ctrl-C (stale byte must not abort the next run)
    js.s.write(b"\x03"); time.sleep(0.2); js.sync()
    check("stale Ctrl-C does not abort the next script", js.line("var s = 0; for (var i = 0; i < 20000; i++) s += i; s") == "199990000")
    out("ctrl-c checks: %d of %d passed" % (ok, n))
    return ok == n

def cmd_bench(js, runs):
    src = open(os.path.join(PORTDIR, "scripts", "bench.js")).read()
    res = {}
    for r in range(runs):
        js.reset(); js.sync()
        o = js.paste(src, 600)
        out("--- run %d" % (r + 1)); out(o)
        for m in re.finditer(r"BENCH (\w+) cycles=(\d+) ms=(\d+) result=(\S+)", o):
            res.setdefault(m.group(1), []).append((int(m.group(2)), int(m.group(3)), m.group(4)))
        m = re.search(r"BENCH heap_use=(\d+) peak=(\d+) size=(\d+)", o)
        if m: res.setdefault("_heap", []).append(tuple(int(x) for x in m.groups()))
    out("=== summary (cycles; ms from the 1 kHz clock)")
    for k, v in res.items():
        if k == "_heap": out("heap after the benchmark (in use, peak, size): " + " ".join(str(x) for x in v)); continue
        c = [x[0] for x in v]; out("%-22s cycles med %d min %d max %d | ms %s | result %s" % (k, statistics.median(c), min(c), max(c), [x[1] for x in v], v[0][2]))

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("port"); ap.add_argument("mode", choices=["tests", "bench", "repl", "peaks", "oom", "ctrlc"])
    ap.add_argument("--runs", type=int, default=3); ap.add_argument("--log"); ap.add_argument("--out"); ap.add_argument("--heap", type=int, default=163832)
    a = ap.parse_args()
    HEAP = a.heap
    if a.log: log = open(a.log, "w")
    js = Js(a.port)
    ok = {"tests": lambda: cmd_tests(js, a.out), "repl": lambda: cmd_repl(js), "bench": lambda: cmd_bench(js, a.runs), "peaks": lambda: cmd_peaks(js), "oom": lambda: cmd_oom(js), "ctrlc": lambda: cmd_ctrlc(js)}[a.mode]()
    sys.exit(0 if ok in (None, True) else 1)
