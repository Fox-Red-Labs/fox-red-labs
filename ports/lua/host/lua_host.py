#!/usr/bin/env python3
"""Drive the Lua prompt on the LP-MSPM33C321A from the Mac: REPL checks, the self-test script, and the benchmark runs.
  <scratch>/venvs/labgrid/bin/python ports/lua/host/lua_host.py check  [--port P] [--log FILE]
  <scratch>/venvs/labgrid/bin/python ports/lua/host/lua_host.py bench  [--port P] [--runs 3] [--log FILE]
Needs pyserial. The port stays open for the whole run. Each run starts with board.reset() so the numbers
and the free heap are those of a fresh boot."""
import argparse, re, statistics, sys, time
import serial

PORT = None   # the probe serial port ending in 1: /dev/cu.usbmodem<your-probe-serial>1
log = None
def out(s):
    print(s)
    if log: log.write(s + "\n"); log.flush()

class Lua:
    def __init__(self, port):
        self.s = serial.Serial(port, 115200, timeout=0.1)
    def read_until(self, pat, limit=30.0):
        buf = b""; t0 = time.time()
        while time.time() - t0 < limit:
            buf += self.s.read(4096)
            if buf.endswith(pat): return buf.decode("latin1")
        return buf.decode("latin1") + "<<TIMEOUT>>"
    def sync(self):
        self.s.write(b"\x03"); self.s.reset_input_buffer(); self.s.write(b"\r")
        return self.read_until(b"> ", 3)
    def line(self, text, limit=30.0):
        """Type one line, return the output between the echo and the next prompt."""
        self.s.reset_input_buffer()
        self.s.write(text.encode() + b"\r")
        r = self.read_until(b"\r\n> ", limit)
        return r
    def paste(self, text, limit=120.0):
        self.s.reset_input_buffer()
        self.s.write(b"\x05"); self.read_until(b"Ctrl-D to run\r\n", 3)
        data = text.replace("\n", "\r").encode()
        for i in range(0, len(data), 64):          # small chunks: the receive ring is 1 kB
            self.s.write(data[i:i + 64]); time.sleep(0.02)
        self.s.write(b"\x04")
        return self.read_until(b"ok\r\n> ", limit)
    def reset(self):
        self.s.reset_input_buffer()
        self.s.write(b"board.reset()\r")
        return self.read_until(b"\r\n> ", 10).split("board.reset()", 1)[-1]

def result(r, echo):
    """Output of a typed line without its echo and the prompt."""
    r = r.replace("\r\n", "\n")
    if r.startswith(echo): r = r[len(echo):]
    return r.rsplit("\n> ", 1)[0].strip("\n")

def check(lua):
    n = ok = 0
    def t(name, text, expect, limit=10.0, contains=False):
        nonlocal n, ok
        r = result(lua.line(text, limit), text)
        good = (expect in r) if contains else (r == expect)
        n += 1; ok += good
        out("%s %s | %s -> %r" % ("PASS" if good else "FAIL", name, text, r))
    boot = lua.reset()
    out("boot: " + repr(boot))
    n += 1; ok += ("Lua 5.4.9" in boot); out("%s banner shows Lua 5.4.9" % ("PASS" if "Lua 5.4.9" in boot else "FAIL"))
    lua.sync()
    t("expression", "1 + 2", "3")
    t("float", "1 / 3", "0.33333333333333")
    t("integer", "2^53 // 1 | 0", "9007199254740992")
    t("string", "('abc'):rep(3)", "abcabcabc")
    t("statement", "x = 41", "")
    t("global kept", "x + 1", "42")
    t("print", "print('a', 'b')", "a\tb")
    t("multiple results", "1, 2, 3", "1\t2\t3")
    t("function def", "function sq(n) return n * n end", "")
    t("call", "sq(12)", "144")
    t("syntax error", "x = = 1", "stdin:1: unexpected symbol near '='", contains=True)
    t("runtime error with traceback", "nilvar.x", "attempt to index a nil value (global 'nilvar')", contains=True)
    t("error object", "error({})", "error object is a table value", contains=True)
    # multi-line input
    lua.s.reset_input_buffer()
    lua.s.write(b"for i = 1, 3 do\r"); a = lua.read_until(b">> ", 3)
    lua.s.write(b"print(i)\r"); b = lua.read_until(b">> ", 3)
    lua.s.write(b"end\r"); c = lua.read_until(b"\r\n> ", 3)
    good = "1\r\n2\r\n3\r\n" in c; n += 1; ok += good
    out("%s multi-line for loop -> %r" % ("PASS" if good else "FAIL", c))
    # editing: backspace, Ctrl-U, history
    lua.s.reset_input_buffer(); lua.s.write(b"1+9\x7f2\r"); r = lua.read_until(b"\r\n> ", 3)
    good = "\r\n3\r\n> " in r; n += 1; ok += good
    out("%s backspace edits the line (1+9<BS>2 gives 3) -> %r" % ("PASS" if good else "FAIL", r))
    lua.s.reset_input_buffer(); lua.s.write(b"garbage\x15 7*6\r"); r = lua.read_until(b"\r\n> ", 3)
    good = "\r\n42\r\n> " in r; n += 1; ok += good
    out("%s Ctrl-U clears the line -> %r" % ("PASS" if good else "FAIL", r))
    lua.s.reset_input_buffer(); lua.s.write(b"3*3\r"); lua.read_until(b"\r\n> ", 3)
    lua.s.write(b"\x1b[A\r"); r = lua.read_until(b"\r\n> ", 3)
    good = "\r\n9\r\n> " in r; n += 1; ok += good
    out("%s Up arrow recalls the last line -> %r" % ("PASS" if good else "FAIL", r))
    # Ctrl-C stops a running loop
    lua.s.reset_input_buffer(); lua.s.write(b"while true do end\r"); time.sleep(0.5); lua.s.write(b"\x03")
    r = lua.read_until(b"\r\n> ", 5)
    good = "interrupted!" in r; n += 1; ok += good
    out("%s Ctrl-C interrupts an endless loop -> %r" % ("PASS" if good else "FAIL", r[:120]))
    t("prompt answers after the interrupt", "6 * 7", "42")
    # memory: recursion without end gives an error, the prompt survives
    t("endless recursion ends in an error", "(function() local function f() return 1 + f() end return f() end)()", "not enough memory", 60, contains=True)
    t("allocation failure is an error", "(function() local t = {} for i = 1, 1e7 do t[i] = i end end)()", "not enough memory", 60, contains=True)
    lua.line("collectgarbage() collectgarbage()", 10)
    r = result(lua.line("print(board.heap())", 10), "print(board.heap())")
    m = re.match(r"(\d+)\t(\d+)\t(\d+)$", r)
    good = bool(m) and int(m.group(1)) > 30000; n += 1; ok += good
    out("%s heap after the two failures, two full collections: largest free block, in use, arena -> %r (a fresh boot has about 149,000 free in one block)" % ("PASS" if good else "FAIL", r))
    # LED: set, read back through the GPIO input stage
    t("led on", "board.led('green', true) return board.led('green')", "true", contains=True)
    t("led off", "board.led('green', false); return board.led('green')", "false", contains=True)
    t("bad led name", "board.led('pink', true)", "invalid option 'pink'", contains=True)
    # built-in scripts
    t("scripts list", "table.concat(board.scripts(), ' ')", "hello selftest blink bench")
    r = lua.line("board.run('selftest')", 30)
    m = re.search(r"SELFTEST (\d+) passed, (\d+) failed", r)
    good = bool(m) and m.group(2) == "0"; n += 1; ok += good
    out("%s built-in selftest script -> %s" % ("PASS" if good else "FAIL", m.group(0) if m else repr(r[-200:])))
    for l in r.replace("\r\n", "\n").split("\n"):
        if l.startswith("FAIL"): out("   " + l)
    r = lua.paste("local a, b = 20, 22\nprint('paste', a + b)\n")
    good = "paste\t42" in r; n += 1; ok += good
    out("%s paste mode runs a two-line chunk -> %r" % ("PASS" if good else "FAIL", r))
    out("CHECKS %d of %d passed" % (ok, n))
    return ok == n

def bench(lua, runs, bench_text):
    rows = {}
    heap = []
    for k in range(runs):
        boot = lua.reset(); lua.sync()
        out("== run %d boot: %r" % (k + 1, boot.strip()))
        r = lua.line("board.heap()", 5); out("   board.heap(): " + result(r, "board.heap()"))
        r = lua.line("print(board.heap())", 5)
        m = re.search(r"(\d+)\t(\d+)\t(\d+)", r)
        if m: heap.append(tuple(int(x) for x in m.groups()))
        r = lua.line("print(collectgarbage('count'))", 5); out("   Lua memory in KB after start: " + result(r, "print(collectgarbage('count'))"))
        r = lua.paste(bench_text, 180)
        for l in r.replace("\r\n", "\n").split("\n"):
            if l.startswith("BENCH") or "rror" in l: out("   " + l)
        for m in re.finditer(r"BENCH (\w+) cycles=(\d+) ms=(\d+) result=(\S+)", r):
            rows.setdefault(m.group(1), []).append((int(m.group(2)), int(m.group(3)), m.group(4)))
    hz = re.search(r"(\d{6,})", result(lua.line("print(board.cpu_hz())", 5), "print(board.cpu_hz())"))   # the clock the board reports
    out("SUMMARY (median of %d runs; cycles at %s MHz)" % (runs, int(hz.group(1)) // 1000000 if hz else "unknown"))
    for name, v in rows.items():
        cyc = [x[0] for x in v]; ms = [x[1] for x in v]
        out("SUMMARY %s cycles_median=%d cycles_all=%s ms_median=%d result=%s" % (name, statistics.median(cyc), cyc, statistics.median(ms), v[0][2]))
    if heap: out("SUMMARY heap_after_start (largest free block, used, arena) = %s" % heap)

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("cmd", choices=["check", "bench"]); ap.add_argument("--port", required=True, help="/dev/cu.usbmodem<your-probe-serial>1")
    ap.add_argument("--runs", type=int, default=3); ap.add_argument("--log"); ap.add_argument("--script", default=None)
    a = ap.parse_args()
    if a.log: log = open(a.log, "w")
    lua = Lua(a.port); lua.sync()
    if a.cmd == "check": sys.exit(0 if check(lua) else 1)
    import os
    p = a.script or os.path.join(os.path.dirname(__file__), "..", "scripts", "bench.lua")
    bench(lua, a.runs, open(p).read())
