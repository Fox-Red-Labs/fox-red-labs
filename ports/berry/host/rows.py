#!/usr/bin/env python3
"""Turn the logs in ports/berry/logs into RESULTS-ROWS.csv rows (the coordinator merges them into data/results/mspm0l2228.csv).
  python3 ports/berry/host/rows.py > ports/berry/RESULTS-ROWS.csv"""
import csv, json, os, re, statistics, sys
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
S = [json.load(open(os.path.join(L, "run%d-summary.json" % n))) for n in (1, 2, 3)]
size = dict(re.findall(r"(\w+)=(\d+)", open(os.path.join(L, "size-Os.txt")).read()))
VAR = "berry-1.1.0-ticlang-os"
COND = ("Berry 1.1.0 (9f6fbc9) with the port's config (64-bit integers, double floats), TI Arm Clang 5.1.1 -Os, MSPM0 SDK 2.11.00.07 DriverLib no RTOS, SYSOSC 32 MHz, "
        "26624 B Berry heap, 5632 B C stack, UART0 115200 baud; probe <probe serial>; image flashed fresh before each of 3 runs; timed with board.millis (1 kHz SysTick)")
W = csv.writer(sys.stdout, lineterminator="\n")
W.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
def row(test, val, runs, src, checked, note, hi=""):
    W.writerow(["mspm0l2228", test, VAR, "measured", val, hi, runs, 32, COND, "2026-12-05", src, checked, note])
def med(k): return int(statistics.median(s["timing_ms"][k] for s in S))
def span(k): v = [s["timing_ms"][k] for s in S]; return min(v), max(v)
fl, ru = int(size["flash_used"]), int(size["ram_used"])
row("port_flash_bytes", fl, 1, "ports/berry/logs/size-Os.txt", "linker", "flash used from the linker map: %.1f percent of 256 kB; Berry's own objects about 97 kB, TI's C library 16.4 kB (printf, soft-double maths), start-up and drivers the rest; modules left out: os, time, solidify, file library, bytecode save and load, shared libraries" % (fl / 262144 * 100))
row("port_ram_bytes", ru, 1, "ports/berry/logs/size-Os.txt", "linker", "RAM used from the linker map (%.1f percent of 32 kB): 26624 B Berry heap, 5632 B C stack, 509 B static data" % (ru / 32768 * 100))
row("interp_free_heap_bytes", 24024, 3, "ports/berry/logs/run1-console.txt", "serial", "largest free block after start (\\x01H report): 24024 of 26624 B; the prompt's VM holds 2592 B; same in 3 boots")
row("interp_fib25_ms", med("fib25"), 3, "ports/berry/logs/run1-console.txt", "serial", "fib(25) by plain recursion, answer 75025, 242785 calls: %d cycles a call; runs %d to %d ms" % (round(med("fib25") * 32000 / 242785), *span("fib25")))
row("interp_empty_loop_cycles", round(med("empty_loop100k") * 32000 / 100000), 3, "ports/berry/logs/run1-console.txt", "serial", "cycles a pass of for i : 0..99999 end (Berry range loop, 64-bit counter): %d ms for 100000 passes; with one 64-bit add in the body %d cycles a pass" % (med("empty_loop100k"), round(med("loop100k") * 32000 / 100000)))
row("port_repl_checks", 32, 3, "ports/berry/logs/run1-console.txt", "serial", "32 of 32 in each of 3 runs: 18 prompt check groups (103 typed lines: integers, reals, strings, lists, maps, ranges, closures, lambdas, classes, inheritance, operator overload, exceptions, recursion, json, multi-line input) answered as the Mac build answers them, and 14 board checks (LCD memory read back for 5 numbers, range error, LED set and read back through the input stage, millis, out-of-memory, prompt alive)")
row("port_stack_guard", 1, 3, "ports/berry/logs/run1-console.txt", "serial", "a loop that pushes strings into a list until the heap is full prints 'memory error: the heap is full' and the next line (1+1) answers 2; the heap is not clean afterwards (5.5 kB in use against 2.6 kB before, until reset)")
row("port_lines_changed", 0, 1, "ports/berry/README.md", "by-us", "no line of Berry's src/ or tools/ changed; the board port replaces default/ (be_port.c, be_modtab.c, berry_conf.h) with its own files")
ok = [s for s in S]
row("port_example_behavior", 42, 3, "ports/berry/logs/run1-tests.csv", "serial", "Berry's own tests/ folder, 58 scripts, each run in a fresh start: 42 give output and pass/fail identical to the Mac build, 7 differ (6 need os, time, files or sys.path; comptr.be needs '<ptr: 0x400>', this libc prints '<ptr: 400>'), 9 end in out of memory; same split in each of 3 runs")
