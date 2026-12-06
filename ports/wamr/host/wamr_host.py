#!/usr/bin/env python3
"""Drive the WAMR image on the LP-AM243 over its serial port and compare every answer with the same .wasm files run in node's own WebAssembly engine (V8).

  wamr_host.py run <image.out> <log> [--port <console>]    load the image (RAM only), run the steps, then the benchmarks, write the log
  wamr_host.py steps                                                      print the steps (JSON, what ref.js reads)

A step loads a module or calls one export with integer arguments. The board answers "RES v" then "OK us", or "TRAP text", or "ERR text".
Results must be equal to V8's. A trap must be the right kind of trap: V8 words its traps differently, so the table TRAPS maps each V8 message
to the text WAMR must give. Steps marked 'board_only' (the board's pool is smaller than the Mac's memory) have their own rule."""
import json, os, re, statistics, subprocess, sys, time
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
MODDIR = os.path.join(HERE, "..", "modules")

def L(m, **k): d = {"load": m}; d.update(k); return d
def F(fn, *a, **k): d = {"fn": fn, "args": list(a)}; d.update(k); return d

STEPS = [L("app"),
  F("run", 2), F("run", 0),
  *[F("fib", n) for n in (0, 1, 2, 10, 20, 24)],
  *[F("bench", n) for n in (0, 1, 1000, 20000, 100000)],
  L("algo"),
  *[F("sort", n) for n in (1, 2, 10, 100, 500, 1000, 2000)],
  *[F("sieve", n) for n in (2, 3, 100, 1000, 10000, 60000)],
  *[F("crc32", n) for n in (1, 100, 4096, 30000)],
  *[F("basel", n) for n in (1, 10, 1000, 100000)],
  F("gcd", 12, 18), F("gcd", 0, 5), F("gcd", 17, 0), F("gcd", 2147483647, 1073741823), F("gcd", -1, 6), F("gcd", 1071, 462),
  F("sort", 20000), F("sieve", 70000), F("sort", 100),            # out of bounds memory, then the instance still works
  L("traps"),
  F("div", 7, 2), F("div", -7, 2), F("div", 1, 0), F("div", -2147483648, -1), F("div", 100, 7),
  F("rem", 7, 3), F("rem", -7, 3), F("rem", 5, 0), F("rem", -2147483648, -1),
  F("oob", 0), F("oob", 65532), F("oob", 65533), F("oob", 65536), F("oob", -1), F("oob", 100),
  F("unreach"), F("recurse", 10), F("recurse", 100), F("recurse", 100000000), F("recurse", 50),
  F("f2i", 0x40490fdb), F("f2i", -1068953637), F("f2i", 0x7fc00000), F("f2i", 0x4f000000), F("f2i", -822083584), F("f2i", 0x7f800000), F("f2i", 0),
  F("icall", 0), F("icall", 1), F("icall", 2), F("icall", -1), F("icall", 0),
  L("grow"),
  F("size"), F("grow", 1), F("size"), F("touch", 131068), F("touch", 131072), F("grow", 2), F("size"), F("touch", 262140),
  F("grow", 8, board_only="pool"), F("size", board_only="pool"), F("grow", 0), F("touch", 100),
  L("bigmem", board_only="oom"), L("app"), F("fib", 20), F("run", 1),
]
# V8 message -> WAMR text. f2i is decided by the argument (NaN or out of range); WAMR keeps the two apart, V8 does not.
TRAPS = [("divide by zero", "integer divide by zero"), ("remainder by zero", "integer divide by zero"),
         ("divide result unrepresentable", "integer overflow"), ("memory access out of bounds", "out of bounds memory access"),
         ("unreachable", "unreachable"), ("Maximum call stack size exceeded", "wasm operand stack overflow"),
         ("function signature mismatch", "indirect call type mismatch"), ("table index is out of bounds", "undefined element")]
def want_trap(step, msg):
    if "float unrepresentable" in msg:
        import struct; bits = step["args"][0] & 0xffffffff; f = struct.unpack("<f", struct.pack("<I", bits))[0]
        return "invalid conversion to integer" if f != f else "integer overflow"
    for k, v in TRAPS:
        if k in msg: return v
    return "?? " + msg

def mac_reference():
    p = subprocess.run(["node", os.path.join(HERE, "ref.js"), MODDIR], input=json.dumps(STEPS), capture_output=True, text=True)
    if p.returncode: sys.exit("node reference failed: " + p.stderr[-500:])
    return json.loads(p.stdout)

def cmd(port, line, secs=60):
    port.write((line + "\n").encode()); port.flush()
    buf = b""; t0 = time.time()
    while time.time() - t0 < secs:
        buf += port.read(4096)
        lines = buf.replace(b"\r", b"").decode("latin-1").split("\n")
        done = [l for l in lines if re.match(r"(OK \d+|TRAP |ERR )", l)]
        if done and buf.endswith(b"\n"): return [l for l in lines if l != ""]
    return [l for l in buf.replace(b"\r", b"").decode("latin-1").split("\n") if l] + ["TIMEOUT"]

def reply(lines):
    """-> dict(kind ok/trap/err, val, out text, us, text)"""
    out = "".join(l + "\n" for l in lines if not re.match(r"(RES |OK \d+|TRAP |ERR |TIMEOUT)", l))
    res = next((int(l[4:]) for l in lines if l.startswith("RES ")), None)
    ok = next((l for l in lines if l.startswith("OK ")), None)
    if ok: return dict(kind="ok", val=res, out=out, us=int(ok.split()[-1]), text=ok, parts=ok.split()[1:])
    tr = next((l for l in lines if l.startswith("TRAP ")), None)
    if tr: return dict(kind="trap", text=tr[5:], out=out, us=None)
    er = next((l for l in lines if l.startswith("ERR ")), None)
    if er: return dict(kind="err", text=er[4:], out=out, us=None)
    return dict(kind="none", text=" | ".join(lines)[:200], out=out, us=None, val=None)

def mem(port):
    r = " ".join(cmd(port, "mem")); m = re.search(r"total=(\d+) free=(\d+) highmark=(\d+)", r)
    return tuple(int(x) for x in m.groups()) if m else None

def proof(port, log):
    ref = mac_reference(); npass = 0; n = 0; rows = []
    def rec(ok, label, note=""):
        nonlocal npass, n
        n += 1; npass += ok
        log.write("%-4s %-34s %s\n" % ("PASS" if ok else "FAIL", label, note))
    cmd(port, "unload")
    free0 = mem(port)
    for s, r in zip(STEPS, ref):
        label = ("load " + s["load"]) if "load" in s else ("%s(%s)" % (s["fn"], ",".join(str(a) for a in s["args"])))
        lines = cmd(port, ("load " + s["load"]) if "load" in s else ("run %s %s" % (s["fn"], " ".join(str(a) for a in s["args"]))).strip())
        b = reply(lines)
        if s.get("board_only") == "oom":
            ok = b["kind"] == "err" and "instantiate" in b["text"]
            rec(ok, label, "board refused cleanly: ERR %s (the Mac instantiates it)" % b["text"]); continue
        if s.get("board_only") == "pool":
            ok = (b["kind"] == "ok" and b["val"] == -1) if s["fn"] == "grow" else (b["kind"] == "ok" and b["val"] == 4)
            rec(ok, label, "board: %s %s (pool is smaller than the 8 pages asked for; the Mac gives 4)" % (b["kind"], b.get("val"))); continue
        if "load" in s:
            ok = b["kind"] == "ok" and len(b["parts"]) == 2
            rec(ok, label, "load %s us, instantiate %s us" % tuple(b["parts"]) if ok else b["text"]); continue
        if r["kind"] == "ok":
            ok = b["kind"] == "ok" and b["val"] == r["val"] and b["out"] == r["out"]
            rec(ok, label, ("= %d  %d us" % (b["val"], b["us"])) if b["kind"] == "ok" else "board %s %s; mac = %d" % (b["kind"], b["text"], r["val"]))
            if ok: rows.append((s["fn"], s["args"], b["us"]))
        else:
            w = want_trap(s, r["msg"])
            ok = b["kind"] == "trap" and (b["text"] == w or (w == "wasm operand stack overflow" and b["text"] == "native stack overflow"))
            rec(ok, label, "TRAP %s (mac: %s)" % (b["text"], r["msg"]) if b["kind"] == "trap" else "board %s %s; mac trap %s" % (b["kind"], b["text"], r["msg"]))
    # the pool must be whole again after the whole run: unload everything and compare
    cmd(port, "unload"); free1 = mem(port)
    rec(free0 is not None and free1 is not None and free0[1] == free1[1], "pool free after all unloads", "free bytes before %s after %s (high-water mark of the run: %s)" % (free0[1], free1[1], free1[2]))
    # 20 load/unload cycles of the biggest module and of a failing one must not leak
    for m in ("app", "algo", "bigmem"):
        for _ in range(10): cmd(port, "load " + m); cmd(port, "unload")
    free2 = mem(port); rec(free0 is not None and free2 is not None and free0[1] == free2[1], "no leak over 30 load and unload cycles", "free bytes before %s after %s" % (free0[1], free2[1]))
    # the prompt is still alive after all of it
    b = reply(cmd(port, "ver")); rec(b["kind"] == "ok", "prompt alive at the end", b["text"])
    return npass, n

# (module, function, args) for the benchmarks; the native function has the same name
BENCH = [("app", "fib", [20]), ("app", "fib", [24]), ("app", "bench", [20000]), ("app", "bench", [200000]), ("algo", "sort", [1000]), ("algo", "sieve", [60000]),
         ("algo", "crc32", [4096]), ("algo", "basel", [100000])]

def bench(port, log, reps=5):
    log.write("\n# benchmarks: median of %d calls on one instance, board microseconds; native = the same algorithm in C on this core, same -Os\n" % reps)
    log.write("# BENCH module function args wasm_us native_us ratio result\n")
    cur = None
    for m, f, a in BENCH:
        if cur != m: cmd(port, "load " + m); cur = m
        ts = []; val = None
        for _ in range(reps):
            b = reply(cmd(port, "run %s %s" % (f, " ".join(map(str, a))))); ts.append(b["us"] or 0); val = b["val"]
        ns = []
        for _ in range(reps):
            c = reply(cmd(port, "nat %s %s" % (f, " ".join(map(str, a))))); ns.append(c["us"]); nval = c["val"]
        w, nn = statistics.median(ts), statistics.median(ns)
        log.write("BENCH %s %s %s %d %d %.1f %d %s\n" % (m, f, ",".join(map(str, a)), w, nn, w / max(nn, 1), val, "native_equal" if nval == val else "NATIVE_DIFFERS"))
    for m in ("app", "algo", "traps", "grow"):
        ls = []; its = []
        for _ in range(reps):
            b = reply(cmd(port, "load " + m)); ls.append(int(b["parts"][0])); its.append(int(b["parts"][1])); cmd(port, "unload")
        log.write("LOAD %s load_us=%d instantiate_us=%d\n" % (m, statistics.median(ls), statistics.median(its)))
    # stack depth: the deepest recursion that still returns
    cmd(port, "load traps"); lo, hi = 1, 100000
    while lo < hi:
        mid = (lo + hi + 1) // 2; b = reply(cmd(port, "run recurse %d" % mid))
        if b["kind"] == "ok": lo = mid
        else: hi = mid - 1
    log.write("DEPTH max_recursion=%d\n" % lo)
    b = reply(cmd(port, "run recurse %d" % (lo + 1))); log.write("DEPTH trap_text=%s\n" % b["text"])
    cmd(port, "load grow"); n = 1
    while True:
        b = reply(cmd(port, "run grow 1"))
        if b["kind"] != "ok" or b["val"] == -1: break
        n += 1
    log.write("GROW pages_before_refusal=%d (pool 655360 bytes, 65536 per page)\n" % n)
    log.write("MEM %s\n" % (mem(port),))
    cmd(port, "unload")

def main():
    if sys.argv[1] == "steps": print(json.dumps(STEPS)); return
    image, logpath = os.path.abspath(sys.argv[2]), sys.argv[3]
    portname = sys.argv[sys.argv.index("--port") + 1] if "--port" in sys.argv else default_port()
    with serial.Serial(portname, 115200, timeout=0.2) as port, open(logpath, "w", buffering=1) as log:
        time.sleep(0.5); port.reset_input_buffer()
        load = subprocess.run([RUN or find_ccs_run(), RAM_RUN, image], capture_output=True, text=True, timeout=240)
        if "FRL_RUN" not in load.stdout: sys.exit("load failed:\n" + load.stdout[-800:] + load.stderr[-800:])
        t0 = time.time(); buf = b""
        while time.time() - t0 < 20 and b"READY" not in buf: buf += port.read(1024)
        time.sleep(0.3); buf += port.read(1024)
        log.write("# board banner: %s\n" % re.sub(r"\(ssh://[^)]*\)", "", buf.decode("latin-1").replace("\r", "").strip()))
        if b"READY" not in buf: log.write("FAIL no banner\n"); print("no banner"); sys.exit(1)
        log.write("# %s\n" % " ".join(cmd(port, "ver")))
        npass, n = proof(port, log)
        log.write("RESULT %d of %d checks pass\n" % (npass, n))
        if "--nobench" not in sys.argv: bench(port, log)
    print("%d of %d" % (npass, n))

main()
