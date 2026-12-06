#!/usr/bin/env python3
"""Drive the EasyLogger test console and check every log line against what the configuration says it must be.
  python3 host/easylogger_test.py --port /dev/cu.usbmodem<serial>1 --log logs/run1     the LP-MSPM0L1306 (921,600 baud)
  python3 host/easylogger_test.py --mac --log logs/mac                                 the same console built for the Mac (out/test/host_ref)
  python3 host/easylogger_test.py --compare logs/run1.transcript logs/mac.transcript   board against Mac, line for line (time stamps masked)
The expected lines are built here from EasyLogger's documented format (level, tag padded to half the tag length, [time], (file:line func),
message, colour codes, newline) and from the configuration the board reports with CFG; nothing is copied from the library's output.
Ends 'EASYLOGGER CHECK: PASS' when every check passed."""
import argparse, collections, json, os, re, subprocess, sys, time

here = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(here, "..", "app", "console.c")

ap = argparse.ArgumentParser()
ap.add_argument("--port"); ap.add_argument("--mac", action="store_true"); ap.add_argument("--log")
ap.add_argument("--compare", nargs=2); ap.add_argument("--baud", type=int, default=921600)
ap.add_argument("--burst", type=int, default=300, help="lines from the main loop and from the timer interrupt, each")
ap.add_argument("--exe", default=os.path.join(here, "..", "out", "test", "host_ref"))
a = ap.parse_args()

def read_transcript(p):
    out = collections.OrderedDict(); key = None
    for ln in open(p):
        ln = ln.rstrip("\n")
        if ln.startswith("@@ "): key = ln[3:]; out[key] = []
        elif key is not None: out[key].append(ln)
    return out
if a.compare:
    A, B = read_transcript(a.compare[0]), read_transcript(a.compare[1])
    same = diff = 0
    for k in A:
        if k not in B: print("only on first:", k); diff += 1; continue
        la, lb = A[k], B[k]
        if k.startswith("BURST"): la, lb = sorted(la), sorted(lb)
        if la == lb: same += len(la)
        else:
            diff += 1; print("DIFF in", k)
            for x, y in zip(la, lb):
                if x != y: print("  first :", x); print("  second:", y); break
            if len(la) != len(lb): print(f"  {len(la)} lines against {len(lb)}")
    for k in B:
        if k not in A: print("only on second:", k); diff += 1
    print(f"{same} lines identical in {len(A) - diff} of {len(A)} commands; {diff} commands differ")
    print("COMPARE: " + ("PASS" if diff == 0 else "FAIL")); sys.exit(0 if diff == 0 else 1)

# ---------------------------------------------------------------- link to the console
class Link:
    def __init__(self):
        if a.mac:
            self.p = subprocess.Popen([a.exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0); self.ser = None
        else:
            import serial
            self.ser = serial.Serial(a.port, a.baud, timeout=0.05); self.ser.reset_input_buffer()
        self.buf = b""
    def _read(self, t):
        if self.ser: return self.ser.read(max(1, self.ser.in_waiting))
        import select
        r, _, _ = select.select([self.p.stdout], [], [], t)
        return os.read(self.p.stdout.fileno(), 65536) if r else b""
    def _write(self, b):
        if self.ser:
            self.ser.write(b); self.ser.flush()
        else: self.p.stdin.write(b)
    def cmd(self, line, timeout=10.0):
        """send one command; return (log lines, control lines, raw bytes) up to its '#DONE' line"""
        name = line.split(" ", 1)[0]
        self._write(line.encode() + b"\n")
        t0 = time.time(); end = ("#DONE " + name).encode()
        while True:
            i = self.buf.find(end + b"\n")
            if i >= 0:
                raw, self.buf = self.buf[:i + len(end) + 1], self.buf[i + len(end) + 1:]
                break
            if time.time() - t0 > timeout: raise SystemExit(f"timeout waiting for #DONE after {line!r}; got {self.buf[-200:]!r}")
            self.buf += self._read(0.2)
        lines = raw.split(b"\n")[:-1]
        logs = [l.decode("latin-1") for l in lines if not l.startswith(b"#")]
        ctl = [l.decode("latin-1") for l in lines if l.startswith(b"#") and not l.startswith(b"#DONE")]
        return logs, ctl, raw
    def drain(self, t=0.5):
        t0 = time.time()
        while time.time() - t0 < t: self.buf += self._read(0.1)
        self.buf = b""
    def close(self):
        if self.ser: self.ser.close()
        else: self.p.stdin.close(); self.p.wait()

# ---------------------------------------------------------------- what the library must print
LV = "AEWIDV"; LVN = ["assert", "error", "warn", "info", "debug", "verbose"]
COL = ["35", "31", "33", "36", "32", "34"]       # F_MAGENTA, F_RED, F_YELLOW, F_CYAN, F_GREEN, F_BLUE, each followed by S_NORMAL "22m"
CSI_END = "\x1b[0m"
F_LVL, F_TAG, F_TIME, F_P, F_T, F_DIR, F_FUNC, F_LINE = 1, 2, 4, 8, 16, 32, 64, 128
DEF_MASK = [0xFF & ~(F_T | F_P), F_LVL | F_TAG | F_TIME, F_LVL | F_TAG | F_TIME, F_LVL | F_TAG | F_TIME,
            0xFF & ~(F_TIME | F_T | F_P), 0xFF & ~(F_TIME | F_T | F_P)]
src_lines = open(SRC).read().split("\n")
MARK = {}
for i, l in enumerate(src_lines, 1):
    m = re.search(r"@line (\w+) \*/", l)
    if m: MARK[m.group(1)] = i
FILE = "app/console.c"
FUNC = {"E": "cmd_emit", "L": "cmd_long", "BURST": "burst_line"}
for fn in FUNC.values(): assert re.search(r"\b" + fn + r"\(", open(SRC).read()), fn
HEXSRC = [(i * 7 + 3) & 255 for i in range(32)] + list(b"EasyLogger 123~!") + [0, 127, 255] + list(b"AZaz09|\\ .\"%d")
assert len(HEXSRC) == 64
re_hexsrc = re.search(r"hexsrc\[64\] = \{(.*?)\};", open(SRC).read(), re.S).group(1)

class Cfg:
    pass
cfg = Cfg()

def prefix(lvl, tag, mask, color, time_s, file=FILE, line=0, func=""):
    s = ""
    if color: s += "\x1b[" + COL[lvl] + ";22m"
    if mask & F_LVL: s += LV[lvl] + "/"
    if mask & F_TAG:
        s += tag
        if len(tag) <= cfg.tagmax // 2: s += " " * (cfg.tagmax // 2 - len(tag))
        s += " "
    if mask & (F_TIME | F_P | F_T):
        s += "["
        if mask & F_TIME:
            s += time_s
            if mask & (F_P | F_T): s += " "
        if mask & F_P:
            s += ""                       # no process name on this port
            if mask & F_T: s += " "
        if mask & F_T: s += ""
        s += "] "
    d = bool(mask & F_DIR and file); f = bool(mask & F_FUNC and func); l = bool(mask & F_LINE and line)
    if d or f or l:
        s += "("
        if d:
            s += file
            if f: s += ":"
            elif l: s += " "
        if l:
            s += str(line)
            if f: s += " "
        if f: s += func
        s += ")"
    return s

def expect(lvl, tag, msg, mask, color_on, time_s, mark=None, file=FILE, func=None):
    """the full line (without newline) EasyLogger must print, with the library's cut at ELOG_LINE_BUF_SIZE"""
    N = cfg.linebuf
    line = MARK.get(mark, 0) if mark else 0
    pre = prefix(lvl, tag, mask, color_on and cfg.color, time_s, file, line, func or "")
    body = pre + msg
    keep = len(body)
    reserve = (len(CSI_END) if cfg.color else 0) + 1      # room kept for the colour end sign (compile-time) and the newline
    if keep + reserve > N: keep = N - reserve
    body = body[:keep]
    if color_on and cfg.color: body += CSI_END
    return body

def timeof(line):
    m = re.search(r"\[(\d{8})[\] ]", line)
    return m.group(1) if m else "00000000"

# ---------------------------------------------------------------- bookkeeping
passed = failed = 0
fails = []
transcript = []
def check(ok, what, detail=""):
    global passed, failed
    if ok: passed += 1
    else:
        failed += 1; fails.append(f"{what} {detail}"); print("FAIL:", what, detail[:300])
def mask_time(l): return re.sub(r"\[\d{8}([\] ])", r"[TTTTTTTT\1", l)
def record(key, logs, ctl=None):
    transcript.append("@@ " + key)
    for l in logs: transcript.append(mask_time(l).replace("\x1b", "<ESC>"))

L = Link()
time.sleep(0.3)
if not a.mac: L.drain(0.5)
logs, ctl, _ = L.cmd("PING"); L.drain(0.1)
logs, ctl, _ = L.cmd("CFG")
m = re.match(r"#CFG name=(\S+) version=(\S+) linebuf=(\d+) color=(\d) tagmax=(\d+) kwmax=(\d+) tags=(\d+) newline=(\d) mode=(\w+)", ctl[0])
cfg.name, cfg.version, cfg.linebuf, cfg.color, cfg.tagmax, cfg.kwmax, cfg.tags, cfg.nl, cfg.mode = m.group(1), m.group(2), int(m.group(3)), int(m.group(4)), int(m.group(5)), int(m.group(6)), int(m.group(7)), int(m.group(8)), m.group(9)
print(f"target {cfg.name}: EasyLogger {cfg.version}, line buffer {cfg.linebuf}, colour {cfg.color}, tag max {cfg.tagmax}, keyword max {cfg.kwmax}, {cfg.tags} per-tag levels, mode {cfg.mode}")
check(cfg.nl == 1 and cfg.version.startswith("2.2"), "CFG line sane", ctl[0])
record("CFG", [])
def run(cmd, timeout=10.0, key=None, masked=True):
    logs, ctl, raw = L.cmd(cmd, timeout)
    if key is not False: record(key or cmd, logs)
    return logs, ctl
def esc(l): return l.replace("\x1b", "<ESC>")
def check_lines(got, want, what):
    ok = got == want
    check(ok, what, f"\n   got : {[esc(g) for g in got][:4]}\n   want: {[esc(w) for w in want][:4]}")

# ---------------------------------------------------------------- 1. every level, every default format, colour on and off
run("DEF")
src_names = ["E0", "E1", "E2", "E3", "E4", "E5"]
n0 = passed
for color_on in (True, False):
    run("CLR 1" if color_on else "CLR 0")
    for lvl in range(6):
        logs, _ = run(f"E {lvl} tagA hello {LVN[lvl]}", key=f"level {lvl} colour {int(color_on)}")
        want = [expect(lvl, "tagA", f"hello {LVN[lvl]}", DEF_MASK[lvl], color_on, timeof(logs[0]) if logs else "0", mark=src_names[lvl], func="cmd_emit")]
        check_lines(logs, want, f"level {LVN[lvl]} colour {int(color_on)} default format")
run("CLR 1")
print(f"1 levels with default format fields, colour on and off: {passed - n0} checks")

# ---------------------------------------------------------------- 2. each format field alone and in combination, every level
n0 = passed
masks = [0x00, F_LVL, F_TAG, F_TIME, F_DIR, F_FUNC, F_LINE, F_P, F_T, F_P | F_T, F_TIME | F_P, F_TIME | F_T, F_TIME | F_P | F_T,
         F_DIR | F_FUNC, F_DIR | F_LINE, F_FUNC | F_LINE, F_DIR | F_FUNC | F_LINE, F_LVL | F_TAG | F_TIME | F_DIR | F_FUNC | F_LINE, 0xFF]
for mask in masks:
    for lvl in range(6):
        run(f"FMT {lvl} {mask:x}", key=False)
        logs, _ = run(f"E {lvl} t msg{lvl}", key=f"fmt {lvl} {mask:02x}")
        want = [expect(lvl, "t", f"msg{lvl}", mask, True, timeof(logs[0]) if logs else "0", mark=src_names[lvl], func="cmd_emit")]
        check_lines(logs, want, f"format mask {mask:02x} at {LVN[lvl]}")
run("DEF")
print(f"2 format fields singly and combined, 19 masks x 6 levels: {passed - n0} checks")

# ---------------------------------------------------------------- 3. time stamp comes from the timer tick
n0 = passed
for i in range(5):
    _, c1 = run("TICKS", key=False)
    logs, _ = run("E 3 t stamp", key=False)
    _, c2 = run("TICKS", key=False)
    t1 = int(re.search(r"ms=(\d+)", c1[0]).group(1)); t2 = int(re.search(r"ms=(\d+)", c2[0]).group(1)); ts = int(timeof(logs[0]))
    check(t1 <= ts <= t2, "time stamp lies between two TICKS readings", f"{t1} {ts} {t2}")
    time.sleep(0.05)
print(f"3 time stamp inside the tick count read before and after: {passed - n0} checks")

# ---------------------------------------------------------------- 4. filters
def emit_all(tag, text="m"):
    out = []
    for lvl in range(6):
        logs, _ = run(f"E {lvl} {tag} {text}", key=False); out += [(lvl, tag, text, l) for l in logs]
    return out
def lines_for(tag, lvls, text="m"):
    return [expect(l, tag, text, DEF_MASK[l], True, "00000000", mark=src_names[l], func="cmd_emit") for l in lvls]
def cmp_set(got, tag, lvls, what, text="m"):
    gl = [x[3] for x in got if x[1] == tag]
    # time stamps differ between lines; mask them on both sides
    want = lines_for(tag, lvls, text)
    gm = [mask_time(g) for g in gl]; wm = [mask_time(w.replace("[0", "[0")) for w in want]
    # a wanted line has the time placeholder 00000000
    check(gm == wm, what, f"\n   got : {[esc(g) for g in gm]}\n   want: {[esc(w) for w in wm]}")

n0 = passed
for k in range(6):
    run("DEF"); run(f"F {k}", key=False)
    got = emit_all("tagA")
    cmp_set(got, "tagA", list(range(0, k + 1)), f"global level filter {k}")
    transcript.append(f"@@ global filter {k}"); transcript += [mask_time(x[3]).replace("\x1b", "<ESC>") for x in got]
run("DEF")
# tag filter: strstr(tag, filter)
run("FT tagA", key=False)
got = emit_all("tagA") + emit_all("tagB") + emit_all("xtagAy")
cmp_set(got, "tagA", range(6), "tag filter 'tagA' lets tagA through"); check(not [x for x in got if x[1] == "tagB"], "tag filter 'tagA' holds tagB back")
cmp_set(got, "xtagAy", range(6), "tag filter 'tagA' lets xtagAy through (substring match)")
transcript.append("@@ tag filter"); transcript += [mask_time(x[3]).replace("\x1b", "<ESC>") for x in got]
run("FT", key=False)
got = emit_all("tagB"); cmp_set(got, "tagB", range(6), "empty tag filter lets everything through")
run("DEF")
# keyword filter: strstr over the whole formatted line
run("FK needle", key=False)
l1, _ = run("E 3 tagA a needle here", key=False); l2, _ = run("E 3 tagA just text", key=False); l3, _ = run("E 1 tagA nee dle", key=False)
check(len(l1) == 1 and "needle" in l1[0], "keyword filter lets a line with the keyword through"); check(l2 == [] and l3 == [], "keyword filter holds back lines without it")
transcript.append("@@ keyword"); transcript += [mask_time(x).replace("\x1b", "<ESC>") for x in l1 + l2 + l3]
run("FK tagA", key=False)
l4, _ = run("E 3 tagA plain", key=False); l5, _ = run("E 3 tagB plain", key=False)
check(len(l4) == 1 and l5 == [], "keyword also matches the tag field of the line (it searches the whole line)")
kw = "K" * (cfg.kwmax + 4)
run(f"FK {kw}", key=False)
l6, _ = run(f"E 3 tagA x{kw[:cfg.kwmax]}y", key=False); l7, _ = run(f"E 3 tagA x{kw}y", key=False); l8, _ = run(f"E 3 tagA x{kw[:cfg.kwmax - 1]}y", key=False)
check(len(l6) == 1 and len(l7) == 1 and l8 == [], f"keyword longer than {cfg.kwmax} is cut to {cfg.kwmax} characters")
run("DEF")
# per-tag level filter
for tagk in (0, 2, 4):
    run("DEF"); run(f"FL tagB {tagk}", key=False)
    gb = emit_all("tagB"); ga = emit_all("tagA")
    cmp_set(gb, "tagB", range(tagk + 1), f"per-tag level {tagk} on tagB"); cmp_set(ga, "tagA", range(6), f"per-tag level on tagB leaves tagA alone ({tagk})")
    transcript.append(f"@@ tag level {tagk}"); transcript += [mask_time(x[3]).replace("\x1b", "<ESC>") for x in gb + ga]
run("FL tagB 5", key=False); gb = emit_all("tagB"); cmp_set(gb, "tagB", range(6), "per-tag level ALL removes the filter")
run("DEF")
# only ELOG_FILTER_TAG_LVL_MAX_NUM tags can hold a level; the next one is not stored
names = ["tagA", "tagB", "tagC", "alpha", "beta", "long"]
for n in names[:cfg.tags]: run(f"FL {n} 0", key=False)
for n in names[:cfg.tags]:
    g = emit_all(n); cmp_set(g, n, [0], f"tag '{n}' restricted to assert level (slot used)")
if cfg.tags < len(names):
    over = names[cfg.tags]; g = emit_all(over); cmp_set(g, over, range(6), f"the {cfg.tags + 1}th restricted tag does not fit in {cfg.tags} slots and logs normally")
run("DEF")
print(f"4 global level, tag, keyword and per-tag level filters: {passed - n0} checks")

# ---------------------------------------------------------------- 5. hex dump against bytes the host knows
def hexlines(width, n, name="hex"):
    out = []
    for i in range(0, n, width):
        s = f"D/HEX {name}: {i:04X}-{i + width - 1:04X}: "
        for j in range(width):
            s += (f"{HEXSRC[i + j]:02X} " if i + j < n else "   ")
            if (j + 1) % 8 == 0: s += " "
        s += "  "
        for j in range(width):
            if i + j < n: c = HEXSRC[i + j]; s += chr(c) if 32 <= c < 127 else "."
        out.append(s)
    return out
n0 = passed
for width in (8, 16, 32):
    for n in (1, 7, 8, 16, 17, 40, 64):
        logs, _ = run(f"H {width} {n}", key=f"hex {width} {n}")
        check_lines(logs, hexlines(width, n), f"hex dump width {width}, {n} bytes")
run("FT zzz", key=False); logs, _ = run("H 16 16", key=False); check(logs == [], "hex dump held back by a tag filter that does not match its name"); run("FT he", key=False)
logs, _ = run("H 16 16", key=False); check(logs == hexlines(16, 16), "hex dump let through by a tag filter that matches its name"); run("DEF")
run("F 3", key=False); logs, _ = run("H 16 16", key=False); check(logs == [], "hex dump (debug level) held back by global level INFO"); run("F 4", key=False)
logs, _ = run("H 16 16", key=False); check(logs == hexlines(16, 16), "hex dump let through at global level DEBUG"); run("DEF")
print(f"5 hex dump against the host's own bytes (and its filters): {passed - n0} checks")

# ---------------------------------------------------------------- 6. a line longer than the buffer is cut where the library cuts it
n0 = passed
N = cfg.linebuf
re_pat = re.search(r"pattern\[\] =(.*?);", open(SRC).read(), re.S).group(1)
PAT = "".join(re.findall(r'"([^"]*)"', re_pat)); assert len(PAT) == 248, len(PAT)
def longmsg(n): return (PAT * 3)[:n]
for lvl, mask_ in ((3, None), (4, None), (1, F_LVL | F_TAG), (0, 0xFF)):
    if mask_ is not None: run(f"FMT {lvl} {mask_:x}", key=False)
    pre_len = len(prefix(lvl, "long", mask_ if mask_ is not None else DEF_MASK[lvl], cfg.color == 1, "00000000", FILE, MARK.get(f"L{lvl}", 0), "cmd_long"))
    edge = N - (len(CSI_END) if cfg.color else 0) - 1 - pre_len     # the longest message that is not cut
    sweep = sorted({0, 1, edge - 3, edge - 1, edge, edge + 1, edge + 2, edge + 10, N - pre_len - 1, N - pre_len, N - pre_len + 1, N, min(2 * N, 500)})
    for n in sweep:
        if n < 0 or n > 500: continue
        logs, _ = run(f"L {lvl} {n}", key=f"long {lvl} {n}")
        t = timeof(logs[0]) if logs else "0"
        mk = f"L{lvl}"
        want = [expect(lvl, "long", longmsg(n), mask_ if mask_ is not None else DEF_MASK[lvl], True, t, mark=mk, func="cmd_long")]
        check_lines(logs, want, f"long line level {lvl}, message {n} characters (buffer {N}, longest uncut {edge})")
run("DEF")
# colour off: the library still reserves the colour end sign room
run("CLR 0", key=False)
for n in (edge - 1, edge, edge + 1, 300):
    logs, _ = run(f"L 3 {n}", key=f"long-nocolour {n}")
    want = [expect(3, "long", longmsg(n), DEF_MASK[3], False, timeof(logs[0]) if logs else "0", mark="L3", func="cmd_long")]
    check_lines(logs, want, f"long line, colour off, message {n} characters")
run("DEF")
print(f"6 lines longer than the {N}-byte buffer, cut where the library cuts: {passed - n0} checks")

# ---------------------------------------------------------------- 7. raw output, output on and off at run time, lock switch
n0 = passed
logs, _ = run("R plain text 123", key="raw"); check_lines(logs, ["plain text 123"], "elog_raw prints the text unchanged")
run("OUT 0", key=False)
tot = []
for lvl in range(6): tot += run(f"E {lvl} tagA off", key=False)[0]
tot += run("H 16 16", key=False)[0]; tot += run("R raw off", key=False)[0]
check(tot == [], "output disabled: no log, hex or raw line gets out")
c, _ = run("PING", key=False)
run("OUT 1", key=False)
got = emit_all("tagA"); cmp_set(got, "tagA", range(6), "output enabled again: all six levels print")
logs, _ = run("R again", key=False); check(logs == ["again"], "raw prints again after enabling")
run("DEF")
print(f"7 raw output and output disabled / enabled at run time: {passed - n0} checks")

info = {}
# ---------------------------------------------------------------- 8. burst: numbered lines from the main loop and the timer interrupt at once
BURST_RE = re.compile(r"^\x1b\[36;22mI/burst {11}\[\d{8}\] ([MI])(\d{5}) ([0-9a-f]{8})\x1b\[0m$") if cfg.color else re.compile(r"^I/burst {11}\[\d{8}\] ([MI])(\d{5}) ([0-9a-f]{8})$")
def chk(c, n): return (n * 2654435761 & 0xFFFFFFFF) ^ (ord(c) * 40503 & 0xFFFFFFFF)
def burst(nm, ni, every, lock=True):
    run("DEF", key=False)
    if not lock: run("LOCK 0", key=False)
    logs, _ = run(f"BURST {nm} {ni} {every}", timeout=120, key=False)
    run("DEF", key=False)
    seen = collections.Counter(); bad = []
    for l in logs:
        m = BURST_RE.match(l)
        if not m or int(m.group(3), 16) != chk(m.group(1), int(m.group(2))): bad.append(l)
        else: seen[(m.group(1), int(m.group(2)))] += 1
    miss = [(c, n) for c, top in (("M", nm), ("I", ni)) for n in range(1, top + 1) if seen[(c, n)] != 1]
    return logs, bad, miss
def stack_now():
    _, c = run("STACK", key=False); return int(re.findall(r"=(\d+)", c[0])[0])
# stack of logging from the main loop alone: every level, the longest line, hex dumps, raw, filters (the interrupt is off here)
run("STACKRESET", key=False)
for lvl in range(6): run(f"E {lvl} tagA stack", key=False); run(f"L {lvl} {N}", key=False)
run("H 32 64", key=False); run("R raw", key=False); run("FK x", key=False); run("E 3 tagA keyword", key=False); run("DEF", key=False)
info["stack_peak_main_loop_only"] = stack_now()
run("STACKRESET", key=False)
n0 = passed
for nm, ni, every in ((a.burst, a.burst // 2, 3), (a.burst, a.burst // 2, 2), (a.burst, a.burst, 1)):
    t0 = time.time(); logs, bad, miss = burst(nm, ni, every); dt = time.time() - t0
    check(not bad, f"burst {nm}+{ni}: every line whole", f"{len(bad)} torn, first {esc(bad[0]) if bad else ''}")
    check(not miss, f"burst {nm}+{ni}: every number once", f"{len(miss)} missing or repeated, first {miss[:5]}")
    check(len(logs) == nm + ni, f"burst {nm}+{ni}: line count", f"{len(logs)}")
    order = "".join(m.group(1) for m in (BURST_RE.match(l) for l in logs) if m)
    sw = sum(1 for x, y in zip(order, order[1:]) if x != y)
    if every > 1 and not a.mac: check(sw >= 20, f"burst {nm}+{ni}: main-loop and interrupt lines really interleave", f"{sw} switches")
    info[f"burst_{every}ms_interleave_switches"] = sw
    transcript.append(f"@@ BURST {nm} {ni} {every}"); transcript += [mask_time(l).replace("\x1b", "<ESC>") for l in logs]
    print(f"   burst {nm} main-loop + {ni} interrupt lines (interrupt every {every} ms): {len(logs)} lines in {dt:.2f} s, {sw} switches between sources, {len(bad)} torn, {len(miss)} missing")
info["stack_peak_with_interrupt_logging"] = stack_now()
# the same burst with the lock switched off must show damage (a test that cannot fail proves nothing)
if not a.mac:   # on the Mac one line leaves in one write(), so the interrupt cannot cut it: the control only means something on the board
    logs, bad, miss = burst(a.burst, a.burst // 2, 3, lock=False)
    neg = len(bad) + len(miss)
    check(neg > 0, "negative control: lock switched off, the same burst is damaged", f"{len(bad)} torn, {len(miss)} missing")
    print(f"   negative control, lock off: {len(logs)} lines, {len(bad)} torn, {len(miss)} missing or repeated")
    info["negative_control_damaged_lines"] = neg
print(f"8 burst from main loop and timer interrupt, no line torn or lost: {passed - n0} checks")

# ---------------------------------------------------------------- numbers: lock, stack, time
run("LOCKRESET", key=False)
for lvl in (3, 4):
    run(f"L {lvl} {max(0, N - 10)}", key=False)
_, c = run("LOCKMAX", key=False); info["lock_max_cycles_longest_line"] = int(c[0].split()[1])
info["line_buffer"] = N
_, c = run("STACK", key=False); info["stack_peak_bytes"], info["stack_total_bytes"] = (int(x) for x in re.findall(r"=(\d+)", c[0]))
logs, c = run("TIME", timeout=60, key=False)
tm = {}
for l in c:
    p = l.split()
    if p[0] == "#T": tm[(p[1], p[2])] = [int(x) for x in p[3:]]
info["time_hundredths_cycles"] = {f"{k[0]}/{k[1]}": v for k, v in tm.items()}
check(len(tm) >= 34, "timing table complete", str(len(tm)))
print("9 lock, stack, timing read:", {k: v for k, v in info.items() if k != "time_hundredths_cycles"})
for what in ("off", "tagfilter", "taglevel", "globallevel", "keyword", "printed"):
    row = [tm.get((what, n)) for n in LVN]
    print(f"   {what:12}", " ".join(f"{(r[0] / 100 if r else float('nan')):9.1f}" for r in row), "cycles per call" + (" (printed: bytes per line " + " ".join(str(r[1]) for r in row if r) + ")" if what == "printed" else ""))

# ---------------------------------------------------------------- end
_, c = run("STACK", key=False); info["stack_peak_bytes_end"] = int(re.findall(r"=(\d+)", c[0])[0])
L.close()
total = passed + failed
print(f"{passed}/{total} checks passed")
res = dict(target=cfg.name, linebuf=cfg.linebuf, mode=cfg.mode, passed=passed, failed=failed, fails=fails[:20], **info)
if a.log:
    json.dump(res, open(a.log + ".json", "w"), indent=1)
    open(a.log + ".transcript", "w").write("\n".join(transcript) + "\n")
ok = failed == 0
print("EASYLOGGER CHECK: " + ("PASS" if ok else "FAIL"))
sys.exit(0 if ok else 1)
