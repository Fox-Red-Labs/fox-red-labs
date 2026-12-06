#!/usr/bin/env python3
"""Make ports/wamr/RESULTS-ROWS.csv from the proof logs (medians of the three runs per interpreter) and the two linker maps.
   python3 ports/wamr/host/rows.py > ports/wamr/RESULTS-ROWS.csv"""
import csv, os, re, statistics, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); P = os.path.join(HERE, ".."); LOGS = os.path.join(P, "logs")
COND = ("compiler=ticlang-4.0.4.LTS;sdk=mcu_plus_sdk_am243x_12_01_00_33;board_rev=unknown;machine=macos-x86_64;-Os; WAMR 2.4.6 (third-party/wamr, Apache-2.0 with LLVM exception) "
        "%s interpreter, libc-builtin only, no WASI, no threads, software bounds checks, 655360-byte pool; R5FSS0-0 at 800 MHz, image run from OCSRAM (RAM load, flash untouched)")
DATE = "2026-12-05"
out = csv.writer(sys.stdout, lineterminator="\n")
out.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
def row(test, var, val, hi, runs, cond, src, chk, note, status="measured"):
    out.writerow(["am243x", test, var, status, val, hi, runs, 800, cond, DATE, src, chk, note])

def load_bytes(img):
    d = open(img, "rb").read(); off, = struct.unpack_from("<I", d, 28); phs, phn = struct.unpack_from("<HH", d, 42); tot = 0
    for i in range(phn):
        t, o, va, pa, fs, ms, fl, al = struct.unpack_from("<8I", d, off + i * phs)
        if t == 1: tot += fs
    return tot
def sect(mapf, name):
    for l in open(mapf):
        m = re.match(r"^%s\s+0\s+([0-9a-f]+)\s+([0-9a-f]+)" % re.escape(name), l)
        if m: return int(m.group(2), 16)
    return 0

for I in ("classic", "fast"):
    var = "wamr-2.4.6-%s-ticlang404-os" % I; cond = COND % I
    img = os.path.join(P, "out-wamr-" + I, "wamr.out"); mp = os.path.join(P, "out-wamr-" + I, "wamr.map")
    logs = [open(os.path.join(LOGS, "proof-%s-run%d.txt" % (I, k))).read() for k in (1, 2, 3)]
    src = "ports/wamr/logs/proof-%s-run3.txt" % I
    fl = load_bytes(img)
    ram = sect(mp, ".bss") + sect(mp, ".sysmem") + sect(mp, ".stack") + 5120 + sect(mp, ".data")
    row("port_flash_bytes", var, fl, "", 1, cond + "; image load size = sum of the program headers of wamr.out (code, read-only data, initialised data, boot sections)", "ports/wamr/logs/size-%s.txt" % I, "linker", "includes the SDK's drivers and C library, the five embedded modules (1.4 kB) and the prompt; no flash is written")
    row("port_ram_bytes", var, ram, "", 1, cond + "; bss + sysmem + C stack 131072 + exception stacks 5120 + data", "ports/wamr/logs/size-%s.txt" % I, "linker", "655360 of it is WAMR's pool, 131072 the C stack; 65536 is a test array for the C versions")
    checks = [int(re.search(r"RESULT (\d+) of (\d+)", t).group(1)) for t in logs]; tot = int(re.search(r"RESULT (\d+) of (\d+)", logs[0]).group(2))
    row("port_repl_checks", var, min(checks), "", 3, cond + "; host/wamr_host.py: %d checks per run: every export result equal to the same .wasm in node (V8), 20 trap checks with WAMR's text, an out-of-memory instantiation refused with the prompt alive, no pool leak over 30 loads" % tot, src, "serial", "%d of %d in each of 3 runs" % (min(checks), tot))
    def grab(pat, group=1, cast=float):
        v = []
        for t in logs:
            m = re.search(pat, t, re.M); v.append(cast(m.group(group)))
        return statistics.median(v), max(v), min(v)
    ini = [int(re.search(r"init_us=(\d+)", t).group(1)) for t in logs]
    row("wamr_init_us", var, statistics.median(ini), "", 3, cond + "; wasm_runtime_full_init with the pool and 4 native symbols, read from the READY line", src, "serial", "median of 3 runs (each a fresh image load)")
    for mod in ("app", "algo"):
        l, _, _ = grab(r"^LOAD %s load_us=(\d+)" % mod); n, _, _ = grab(r"^LOAD %s load_us=\d+ instantiate_us=(\d+)" % mod)
        row("wamr_load_us", var + "-" + mod, l, "", 3, cond + "; wasm_runtime_load, median of 5 per run, module %s" % mod, src, "serial", "app is the 346-byte module also used by ports/wasm3 (wasm3 measured 1.03 ms to load it on the Cortex-M0+ at 80 MHz)" if mod == "app" else "713-byte module")
        row("wamr_instantiate_us", var + "-" + mod, n, "", 3, cond + "; wasm_runtime_instantiate with a 32 kB wasm stack, median of 5 per run, module %s" % mod, src, "serial", "algo owns one 64 kB memory page that is cleared at instantiation" if mod == "algo" else "no linear memory")
    for mod, fn, a, key in (("app", "fib", "20", "fib20"), ("app", "fib", "24", "fib24"), ("app", "bench", "20000", "loop20k"), ("app", "bench", "200000", "loop200k"),
                            ("algo", "sort", "1000", "sort1000"), ("algo", "sieve", "60000", "sieve60000"), ("algo", "crc32", "4096", "crc4096"), ("algo", "basel", "100000", "basel100k")):
        pat = r"^BENCH %s %s %s (\d+) (\d+) ([\d.]+)" % (mod, fn, a)
        w, whi, wlo = grab(pat, 1); n, _, _ = grab(pat, 2); r, _, _ = grab(pat, 3)
        row("wamr_time_us", var + "-" + key, w, whi, 3, cond + "; median of 5 calls per run on one instance, board's own clock; value is the median of 3 runs, value_hi the slowest", src, "serial", "same function in C on this core: %d us" % n)
        if key not in ("fib24", "loop200k"):
            row("wasm_slowdown_fib20" if key == "fib20" else "wasm_slowdown_loop20k" if key == "loop20k" else "wamr_slowdown_x", var.replace("ticlang404-os", "board") if key in ("fib20", "loop20k") else var + "-" + key, round(w / n, 1), "", 3, cond + "; %s in WebAssembly against the same algorithm in C (-Os) on the same core, both timed by the board's clock" % key, src, "serial", "wasm3 v0.9.0 on the Cortex-M0+ at 80 MHz: %s" % ("43.5" if key == "fib20" else "28.9" if key == "loop20k" else "no equivalent module there"))
        if I == "classic" and key not in ("fib24", "loop200k"):
            row("wamr_time_us", "native-c-ticlang404-os-" + key, n, "", 3, "compiler=ticlang-4.0.4.LTS;sdk=mcu_plus_sdk_am243x_12_01_00_33;board_rev=unknown;machine=macos-x86_64;-Os; the same algorithm in C (board/native.c) on R5FSS0-0 at 800 MHz, from OCSRAM; median of 5 calls per run", src, "serial", "median of 3 runs")
    hm, _, _ = grab(r"^MEM \(\d+, \d+, (\d+)\)")
    dep, _, _ = grab(r"^DEPTH max_recursion=(\d+)")
    row("wamr_max_recursion", var, dep, "", 3, cond + "; deepest recurse(n) that returns with a 32 kB wasm stack, binary search; the next depth traps with 'wasm operand stack overflow'", src, "serial", "")
    row("wamr_pool_highmark_bytes", var, hm, "", 3, cond + "; high-water mark of the 655360-byte pool over one whole proof run (a module with a 64 kB page, up to 4 pages of memory.grow)", src, "serial", "")
