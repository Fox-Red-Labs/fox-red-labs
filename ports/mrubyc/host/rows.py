#!/usr/bin/env python3
"""Turn the logs in ports/mrubyc/logs into RESULTS-ROWS.csv rows (the coordinator merges them into data/results/mspm0l2228.csv).
  python3 ports/mrubyc/host/rows.py > ports/mrubyc/RESULTS-ROWS.csv
Reads logs/run{1,2,3}-summary.json, logs/size.txt, logs/ladder.txt, logs/int64-summary.json (speed of the 64-bit image), logs/clock.json."""
import csv, json, os, re, statistics, sys
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
J = lambda n: json.load(open(os.path.join(L, n)))
S = [J("run%d-summary.json" % n) for n in (1, 2, 3)]
size = dict(re.findall(r"(\w+)=(\d+)", open(os.path.join(L, "size.txt")).read().split("\n")[0]))
VAR = "mrubyc-4.0.0-ticlang-os"
COND = ("mruby/c 4.0.0 (release tag release4.0.0) default config except double-precision Float and Math on (32-bit Integer), TI Arm Clang 5.1.1 -Os -DNDEBUG, MSPM0 SDK 2.11.00.07 DriverLib no RTOS, "
        "SYSOSC 32 MHz, 21,696 B VM pool, 4,096 B C stack, 4,096 B RAM buffer for bytecode, UART0 115200 baud; probe <probe serial>; image flashed fresh before each of 3 runs; timed with Board.millis (1 kHz SysTick)")
W = csv.writer(sys.stdout, lineterminator="\n")
W.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
def row(test, val, runs, src, checked, note, hi="", var=VAR, cond=COND):
    W.writerow(["mspm0l2228", test, var, "measured", val, hi, runs, 32, cond, "2026-12-05", src, checked, note])
def bench(k): return [s["bench"][k]["ms"] for s in S]
def med(k): return int(statistics.median(bench(k)))
fl, ru = int(size["flash_used"]), int(size["ram_used"])
row("port_flash_bytes", fl, 1, "ports/mrubyc/logs/size.txt", "linker", "flash used from the linker map: %.1f percent of 256 kB; mruby/c's objects about 63 kB, TI's C library (printf with floats, soft-double maths, libm) 12.9 kB; 64-bit Integer adds %d B, single-precision Float saves %d B (logs/ladder.txt)" % (fl / 262144 * 100, int(open(os.path.join(L, "ladder.txt")).read().split("int64:")[1].split("flash_used=")[1].split()[0]) - fl, fl - int(open(os.path.join(L, "ladder.txt")).read().split("float32:")[1].split("flash_used=")[1].split()[0])))
row("port_ram_bytes", ru, 1, "ports/mrubyc/logs/size.txt", "linker", "RAM used from the linker map (%.2f percent of 32 kB): %s B VM pool, %s B C stack, %s B bytecode buffer, %s B static data" % (ru / 32768 * 100, size["pool_bytes"], size["stack_bytes"], size["prog_buf_bytes"], size["static_ram"]))
st = S[0]["tests"]
row("interp_free_heap_bytes", 16648, 3, "ports/mrubyc/logs/run1-console.txt", "serial", "TOTAL free bytes of the 21696 B pool after the boot program ended (4704 B in use, 15 fragments; the allocator does not report its largest block): same in 3 boots")
row("interp_fib25_ms", med("fib25"), 3, "ports/mrubyc/logs/run1-console.txt", "serial", "fib(25) by plain recursion (def fib with ?:), answer 75025, 242785 calls: %d cycles a call; runs %s ms" % (round(med("fib25") * 32000 / 242785), " ".join(str(x) for x in bench("fib25"))))
row("interp_empty_loop_cycles", round(med("range_each_empty") * 32000 / 100000), 3, "ports/mrubyc/logs/run1-console.txt", "serial", "cycles a pass of (0..99999).each { |i| } (a block call a pass, the same shape as Berry's range loop): %d ms for 100000 passes; a while loop with one add %d cycles a pass, the same loop with one more add %d" % (med("range_each_empty"), round(med("while_empty") * 32000 / 100000), round(med("while_sum") * 32000 / 100000)))
tt = sum(r["lines"] for r in st if r["status"] == "same")
row("port_repl_checks", S[0]["checks"][0], 3, "ports/mrubyc/logs/run1-console.txt", "serial", "%d of %d board checks in each of 3 runs (boot program output, LCD memory read back for 5 numbers, sleep_ms(500) measured 497..560 ms, built-in demo, out of memory ends in an abort and the board restarts, a test runs after it, bench answers equal the Mac build's); plus %d of %d test programs print the same lines as the same VM on the Mac (%d of %d lines)" % (S[0]["checks"][0], S[0]["checks"][1], S[0]["tests_same"], S[0]["tests_n"], S[0]["lines_same"], S[0]["lines_n"]))
row("port_stack_guard", 1, 3, "ports/mrubyc/logs/run1-console.txt", "serial", "a program that appends strings to an array until the 21696 B pool is full prints 'Fatal error: Out of memory.', the port restarts the chip and prints the banner again within a second; the next program runs; there is no Ruby-level exception for it")
row("port_lines_changed", 0, 1, "ports/mrubyc/README.md", "by-us", "no line of mruby/c's src/ changed; hal.h and hal.c are the port's own (start from hal/minimal.h)")
row("port_example_behavior", S[0]["tests_same"], 3, "ports/mrubyc/logs/run1-tests.csv", "serial", "%d of %d test programs (the 12 supported-feature programs, 8 of them single files, and 9 'unsupported' programs that print which statements mruby/c cannot run) print line for line what mruby/c 4.0.0 built for the Mac prints; each run was started by a chip restart; same result in each of 3 runs" % (S[0]["tests_same"], S[0]["tests_n"]))
if os.path.exists(os.path.join(L, "int64-summary.json")):
    I = J("int64-summary.json"); b = I["bench"]
    cond = COND.replace("(32-bit Integer)", "with MRBC_INT64").replace("-Os -DNDEBUG", "-Os -DNDEBUG -DMRBC_INT64")
    v = "mrubyc-4.0.0-int64-ticlang-os"
    row("port_flash_bytes", int(open(os.path.join(L, "ladder.txt")).read().split("int64:")[1].split("flash_used=")[1].split()[0]), 1, "ports/mrubyc/logs/ladder.txt", "linker", "64-bit Integer build (the integer width Berry and Lua use)", var=v, cond=cond)
    row("interp_fib25_ms", b["fib25"]["ms"], 1, "ports/mrubyc/logs/int64-console.txt", "serial", "64-bit Integer build: %d cycles a call; the loop sum 4999950000 prints right (%s)" % (round(b["fib25"]["ms"] * 32000 / 242785), b["range_each_sum"]["answer"]), var=v, cond=cond)
C = J("clock.json") if os.path.exists(os.path.join(L, "clock.json")) else None
if C and abs(C["error_ppm"]) > 1000:        # only a disagreement of more than 0.1 percent over 5 minutes or more is a row
    W.writerow(["mspm0l2228", "port_clock_error_ppm", VAR, "measured", round(C["error_ppm"], 1), "", 1, 32, "board millisecond counter (SysTick from SYSOSC 32 MHz) against the Mac clock: a program prints Board.millis once a second, the host stamps each line, least-squares line over %d samples and %.0f s" % (C["samples"], C["window_s"]),
                "2026-12-05", "ports/mrubyc/logs/clock.json", "host-clock", "board ms per Mac second %.3f; residual rms %.1f ms (serial and USB jitter)" % (C["board_ms_per_mac_s"], C["residual_rms_ms"])])
