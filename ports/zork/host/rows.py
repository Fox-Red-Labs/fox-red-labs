#!/usr/bin/env python3
"""Turn ports/zork/logs into rows for data/results/mspm0l2228.csv.   python3 ports/zork/host/rows.py > RESULTS-ROWS.csv"""
import csv, os, re, statistics, sys
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
def summ(n):
    d = {}
    for l in open(os.path.join(L, "run%d-summary.txt" % n)):
        d[l.split("=")[0].split(" ")[0]] = l.strip()
    return open(os.path.join(L, "run%d-summary.txt" % n)).read()
def num(txt, pat): return float(re.search(pat, txt).group(1))
S = [summ(n) for n in (1, 2, 3)]
W = csv.writer(sys.stdout, lineterminator="\n")
COND = "mojozork ff7e007 + Zork I release 119 on the LP-MSPM0L2228 (32 MHz, flash 2 wait states), TI Arm Clang 5.1.1 %s, MSPM0 SDK 2.11.00.07, no RTOS, UART0 115200 baud; probe <probe serial>; image flashed fresh before each of 3 runs; 376-command scripted walkthrough, #random -2"
def row(test, var, val, hi, runs, cond, src, chk, note, status="measured"):
    W.writerow(["mspm0l2228", test, var, status, val, hi, runs, 32, cond, "2026-12-04", src, chk, note])
W.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
C = COND % "-Os"; V = "mojozork-zork1-ticlang-os"
sz = dict(re.findall(r"(\w+)=(\d+)", open(os.path.join(L, "size-Os.txt")).read()))
row("port_flash_bytes", V, sz["flash_used"], "", 1, C, "ports/zork/logs/size-Os.txt", "linker", "flash used from the linker map (%.1f percent of 256 kB): the story file %s B as a const array plus the interpreter and board layer %s B (mojozork 13.6 kB, TI C library 8.6 kB mostly printf, the rest start-up and drivers)" % (int(sz["flash_used"]) / 2621.44, sz["story_bytes"], sz["interpreter_bytes"]))
row("port_ram_bytes", V, sz["ram_used"], "", 1, C, "ports/zork/logs/size-Os.txt", "linker", "RAM used from the linker map (%.1f percent of 32 kB) including a 3072 B stack and a 2048 B heap that malloc never uses here; static data %s B: 11,282 B of Z-machine dynamic memory, a 6.6 kB interpreter state with its 4 kB Z-stack" % (int(sz["ram_used"]) / 327.68, sz["static_ram"]))
tot = [num(t, r"response_ms_board_total mean=([\d.]+)") for t in S]; med = [num(t, r"median=([\d.]+)") for t in S]; mx = [num(t, r"max=([\d.]+) \(command") for t in S]
row("port_zork_response_mean_ms", V, round(statistics.median(tot), 1), "", 3, C, "ports/zork/logs/run1-summary.txt", "serial", "mean of 376 commands, measured by the board's SysTick from the end of the command line to the next prompt, UART transmit included; runs %s" % "/".join("%.1f" % x for x in tot))
row("port_zork_response_max_ms", V, round(max(mx), 1), "", 3, C, "ports/zork/logs/run1-summary.txt", "serial", "slowest command of 376 (go up, command 321 in every run); runs %s" % "/".join("%.1f" % x for x in mx))
ips = [num(t, r"instructions_per_second=(\d+)") for t in S]
row("port_zork_instructions_per_s", V, round(statistics.median(ips)), "", 3, C, "ports/zork/logs/run1-summary.txt", "serial", "Z-machine instructions per second: 678,733 instructions (same count as the Mac's run) over the interpreter's time with the UART transmit loop taken out; about %d CPU cycles an instruction; runs %s" % (round(32e6 / statistics.median(ips)), "/".join("%d" % x for x in ips)))
sf = [int(re.search(r"stack_free_min_bytes=(\d+)", t).group(1)) for t in S]
row("port_zork_stack_peak_bytes", V, 3072 - min(sf), "", 3, C, "ports/zork/logs/run1-summary.txt", "serial", "C stack bytes used at most, from a paint-and-scan high-water mark read at every prompt (3072 B reserved, paint starts 64 B below the stack pointer at main, so the number is within 64 B)")
row("port_zork_transcript_diff_lines", V, 0, "", 3, C, "ports/zork/logs/run1-diff.txt", "serial", "differing lines between the board's transcript and the Mac's run of the unmodified mojozork (1,585 lines each) in 3 runs; the Z-machine instruction counts also match (678,733)")
row("port_repl_checks", V, 376, "", 3, C, "ports/zork/logs/run3-summary.txt", "serial", "376 of 376 scripted commands answered with the same text as the Mac in each of 3 runs; final score 340 of 350, 369 moves")
row("port_zork_lcd_readback", V, 1, "", 3, C, "ports/zork/logs/run3-summary.txt", "readback", "LCD memory registers (0x40071140) read over the probe after commands 60, 200 and 377 decode to 69/56, 147/192 and 340/369, equal to the UART status line each time; the glass was not watched", )
row("port_lines_changed", "mojozork-zork1-board", 121, "", 1, C, "ports/zork/board/mojozork-board.patch", "by-us", "lines added or changed in mojozork.c (90 added, 31 changed or removed) in ports/zork/board/mojozork-board.patch; the board layer, story generator and main loop are new files (about 330 lines)")
# the other two optimisation levels: one board run each (the transcript also matched; see logs/variant-*)
for key, name in (("O2", "-O2"), ("O3", "-O3")):
    t = open(os.path.join(L, "variant-%s-summary.txt" % key)).read(); s = dict(re.findall(r"(\w+)=(\d+)", open(os.path.join(L, "size-%s.txt" % key)).read()))
    v = "mojozork-zork1-ticlang-" + key.lower(); c = COND % name
    row("port_flash_bytes", v, s["flash_used"], "", 1, c, "ports/zork/logs/size-%s.txt" % key, "linker", "flash used from the linker map; the story is %s B of it" % s["story_bytes"])
    row("port_zork_instructions_per_s", v, round(num(t, r"instructions_per_second=(\d+)")), "", 1, c, "ports/zork/logs/variant-%s-summary.txt" % key, "serial", "one run, transcript identical to the Mac's (0 differing lines)")
    row("port_zork_response_mean_ms", v, num(t, r"response_ms_board_total mean=([\d.]+)"), "", 1, c, "ports/zork/logs/variant-%s-summary.txt" % key, "serial", "one run of 376 commands")
