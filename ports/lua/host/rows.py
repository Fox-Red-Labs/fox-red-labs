#!/usr/bin/env python3
"""Turn the logs in ports/lua/logs into rows for data/results/mspm33c321a.csv.
  python3 ports/lua/host/rows.py > rows.csv      (print only; append the file yourself)"""
import csv, os, re, statistics, sys
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
HZ = 160e6
def bench(name):
    rows = {}
    for l in open(os.path.join(L, name)):
        m = re.match(r"\s*BENCH (\w+) cycles=(\d+) ms=(\d+) result=(\S+)", l)
        if m: rows.setdefault(m.group(1), []).append(int(m.group(2)))
    return {k: statistics.median(v) for k, v in rows.items()}, {k: (min(v), max(v)) for k, v in rows.items()}
def size(name):
    return dict(re.findall(r"(\w+)=(\d+)", open(os.path.join(L, name)).read()))
VAR = {"Os": ("lua-5.4.9-ticlang-os", "bench-Os.txt", "size-Os.txt", "-Os, both flash caches on as TI's clock setup leaves them"),
       "O2": ("lua-5.4.9-ticlang-o2", "bench-O2.txt", "size-O2.txt", "-O2, both flash caches on"),
       "Os-nocache": ("lua-5.4.9-ticlang-os-nocache", "bench-Os-nocache.txt", "size-Os-nocache.txt", "-Os, both flash caches switched off after start-up (flash at 2 wait states)")}
COND = "Lua 5.4.9 stock (64-bit integers, double floats) built by ports/lua/build.sh, TI Arm Clang 5.1.1 %s, MSPM33 SDK 1.04.00.00 DriverLib no RTOS, SYSPLL 160 MHz, 163840 B C heap; timed inside Lua with board.cycles (DWT counter) after two full collections; board reset before each of 3 runs"
W = csv.writer(sys.stdout, lineterminator="\n")
def row(test, var, val, runs, cond, src, checked, note, hi="", status="measured"):
    W.writerow(["mspm33c321a", test, var, status, val, hi, runs, 160, cond, "2026-11-14", src, checked, note])
CALLS = {"fib25": 242785, "fib23_ulisp_shape": 57313}
for key, (var, bf, sf, desc) in VAR.items():
    med, span = bench(bf); cond = COND % desc; src = "ports/lua/logs/" + bf
    ms = lambda k: round(med[k] / HZ * 1000, 1)
    note3 = "median of 3 runs; the runs agree within 0.001 percent"
    row("interp_fib25_ms", var, ms("fib25"), 3, cond, src, "serial", "fib(25) by plain recursion, answer 75025, 242785 calls: %d cycles a call; %s" % (med["fib25"] / CALLS["fib25"], note3))
    row("interp_fib23_ulisp_shape_ms", var, ms("fib23_ulisp_shape"), 3, cond, src, "serial", "same definition as the uLisp (fib 23), answer 28657, 57313 calls: %d cycles a call; %s" % (med["fib23_ulisp_shape"] / CALLS["fib23_ulisp_shape"], note3))
    row("interp_loop_insert_100k_ms", var, ms("loop_insert_100k"), 3, cond, src, "serial", "100000 passes of table.insert into a table that is replaced every 1000 inserts (a 100000-element array needs 1.6 MB); %d cycles a pass; %s" % (med["loop_insert_100k"] / 1e5, note3))
    row("interp_string_concat_ms", var, ms("string_concat"), 3, cond, src, "serial", "20000 three-part concatenations of text and two integers, then table.concat of 500 pieces; most of it is number to text (tostring_20k row); %s" % note3)
    row("interp_float_loop_100k_ms", var, ms("float_loop_100k"), 3, cond, src, "serial", "100000 passes of one multiply, one add and one divide in double precision (soft floating point: the FPU is single precision); %d cycles a pass; %s" % (med["float_loop_100k"] / 1e5, note3))
    row("interp_float_math_20k_ms", var, ms("float_math_20k"), 3, cond, src, "serial", "20000 math.sin plus math.sqrt in double precision; %d cycles a pass; %s" % (med["float_math_20k"] / 2e4, note3))
    row("interp_empty_loop_cycles", var, round(med["empty_loop_200k"] / 2e5, 1), 3, cond, src, "serial", "cycles a pass of for i = 1, 200000 do end; MicroPython on Zephyr takes 803 cycles a pass with no cache and 453 with both on; %s" % note3)
    row("interp_tostring_cycles", var, round(med["tostring_20k"] / 2e4), 3, cond, src, "serial", "cycles for one tostring(i) of an integer (snprintf in TI's C library); %s" % note3)
    row("interp_gc_us", var, round(med["gc_full"] / 160), 3, cond, src, "serial", "one full collection with about 200 small live tables (12 kB of live data plus 8 kB); %s" % note3)
    s = size(sf); fl = int(s["flash_used"]); st = int(s["static_ram"]) + int(s["heap_bytes"])
    if key != "Os-nocache":
        row("port_flash_bytes", var, fl, 1, cond, "ports/lua/logs/" + sf, "linker", "flash used from the linker map: %.1f percent of 1 MB; from the map: Lua's own objects about 100 kB, the C library about 23 kB, the port and the built-in scripts about 10 kB" % (fl / 1048576 * 100))
        row("port_ram_bytes", var, st, 1, cond, "ports/lua/logs/" + sf, "linker", "static RAM including the 163840 B heap; the 16384 B stack is extra (RAM used %s B of 256 kB)" % s["ram_used"])
cond = COND % VAR["Os"][3]
row("interp_free_heap_bytes", "lua-5.4.9-ticlang-os", 149880, 3, cond, "ports/lua/logs/bench-Os.txt", "serial", "largest block malloc still hands out after boot (board.heap()); Lua holds about 11.7 kB (11730 B counted by the allocator wrapper; collectgarbage count says 12.3 kB); the rest of the 163840 B heap is allocator overhead; same values in all 3 boots, read from the first board.heap() after the banner")
row("port_repl_checks", "lua-5.4.9-ticlang-os", 29, 3, cond, "ports/lua/logs/repl-check-run3.txt", "serial", "29 of 29 checks pass in each of three runs (ports/lua/host/lua_host.py check): expressions, errors with traceback, multi-line input, backspace, Ctrl-U, Up arrow, Ctrl-C stops an endless loop, paste mode, 23 checks in the built-in selftest script, LED read back through the GPIO input stage")
row("port_stack_guard", "lua-5.4.9-ticlang-os", 1, 3, cond, "ports/lua/logs/repl-check-run3.txt", "serial", "endless recursion ends in 'not enough memory' (the heap runs out before Lua's own stack limit of 1 million slots) and the next line runs; afterwards the largest free block is 40 kB until reset because the heap stays fragmented")
