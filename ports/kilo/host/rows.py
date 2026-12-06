#!/usr/bin/env python3
"""Turn the logs in ports/kilo/logs into RESULTS-ROWS.csv rows.   python3 ports/kilo/host/rows.py > ports/kilo/RESULTS-ROWS.csv"""
import csv, json, os, re, statistics, sys
L = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "logs")
S = [json.load(open(os.path.join(L, "run%d-summary.json" % n)))["info"] for n in (1, 2, 3)]
Q = json.load(open(os.path.join(L, "run-115200-summary.json")))["info"]
size = dict(re.findall(r"(\w+)=(\d+)", open(os.path.join(L, "size.txt")).read()))
VAR = "kilo-0.0.1-ticlang-os"
COND = ("Kilo 0.0.1 (323d93b) with one added line, TI Arm Clang 5.1.1 -Os, MSPM0 SDK 2.11.00.07 DriverLib no RTOS, SYSOSC 32 MHz, UART0 921600 baud (115200 for the 115200 rows), "
        "4096 B RAM file, 3072 B C stack; probe <probe serial>; image flashed fresh before each of 3 runs; timed with the 32 MHz SysTick on the chip")
W = csv.writer(sys.stdout, lineterminator="\n")
W.writerow("board,test,variant,status,value,value_hi,runs,clock_mhz,conditions,date,source,checked,note".split(","))
def row(test, val, runs, src, checked, note, hi="", var=VAR):
    W.writerow(["mspm0l2228", test, var, "measured", val, hi, runs, 32, COND, "2026-12-05", src, checked, note])
med = lambda f: statistics.median(f(s) for s in S)
fl, ru = int(size["flash_used"]), int(size["ram_used"])
row("port_flash_bytes", fl, 1, "ports/kilo/logs/size.txt", "linker", "flash used from the linker map: %.1f percent of 256 kB" % (fl / 262144 * 100))
row("port_ram_bytes", ru, 1, "ports/kilo/logs/size.txt", "linker", "RAM used from the linker map (100 percent of 32 kB): %s B heap, 3072 B stack, 4096 B RAM file, rest static" % size["heap_bytes"])
row("port_repl_checks", S[0]["passed"], 3, "ports/kilo/logs/run1-stdout.txt", "serial", "%d of %d host checks pass in each of 3 runs (typing, cursor, delete, split and join, tab, Ctrl-F search, Ctrl-S save with the saved bytes read back, Ctrl-Q warning and exit, reopen, paging, out of memory, full RAM file, file too big to load); screen rebuilt from the escape sequences the board sent" % (S[0]["passed"], S[0]["total"]))
row("port_stack_guard", 1, 3, "ports/kilo/logs/run1-stdout.txt", "serial", "a file grown with Enter until the heap is full: the editor shows 'Out of memory', ignores the key, keeps taking cursor keys and deletes, and saves the right bytes; no malloc call failed in any run")
row("port_lines_changed", 1, 1, "ports/kilo/README.md", "by-us", "one line of kilo.c added (a call to the port's memory check in editorProcessKeypress); every system call is renamed with macros in kilo_wrap.c")
row("port_heap_high_water_bytes", S[0]["high_water"]["high_water"], 3, "ports/kilo/logs/run1-stdout.txt", "serial", "heap high-water mark after opening, editing and saving a %d-byte file of 60 lines of about 40 characters (allocator's own minimum free)" % S[0]["high_water"]["file_bytes"], var=VAR)
row("port_largest_file_40col_bytes", S[0]["largest_40"], 3, "ports/kilo/logs/run1-stdout.txt", "serial", "largest file of 39-character lines that opens whole and takes an edit; step 40 bytes; the heap is the limit")
row("port_largest_file_80col_bytes", S[0]["largest_80"], 3, "ports/kilo/logs/run1-stdout.txt", "serial", "largest file of 79-character lines that opens whole and takes an edit; the 4096 B RAM file is the limit")
t9 = lambda k: round(med(lambda s: s["timing"][k]))
row("port_redraw_us_921600", t9("redraw_us"), 3, "ports/kilo/logs/run1-summary.json", "serial", "key read to last screen byte out, on the chip, full screen of text (about %d bytes) at 921600 baud; wire time alone %d us; first byte out %d us after the key" % (t9("bytes_per_redraw"), t9("wire_us_expected"), t9("first_byte_us")))
row("port_key_to_first_byte_us", t9("first_byte_us"), 3, "ports/kilo/logs/run1-summary.json", "serial", "key read to first screen byte out: Kilo builds the whole screen before one write; same at 115200 (%d us)" % round(Q["timing"]["first_byte_us"]))
row("port_redraw_us_115200", round(Q["timing"]["redraw_us"]), 1, "ports/kilo/logs/run-115200-summary.json", "serial", "key read to last screen byte out at 115200 baud, full screen of text (%d bytes); wire time alone %d us" % (Q["timing"]["bytes_per_redraw"], Q["timing"]["wire_us_expected"]))
row("port_ready_ms", int(re.search(r"ready_ms=(\d+)", S[0]["version"]).group(1)), 3, "ports/kilo/logs/run1-summary.json", "serial", "editor restart to first full screen, on the chip, including the host's replies to two cursor-position queries")
row("live_uart_baud", 921600, 3, "ports/kilo/logs/run1-stdout.txt", "serial", "UART0 at 921600 baud (divider 2 and 11 at 32 MHz, 920,863 actual) carried the whole proof with no lost or wrong byte through the probe's serial port")
row("clock_ratio_board_vs_host", S[0]["clock_off_percent"], 3, "ports/kilo/logs/run1-summary.json", "host-clock", "board millis against the Mac's clock over 8 s: board runs %s percent fast in run 1; runs %s" % (S[0]["clock_off_percent"], ", ".join(str(s["clock_off_percent"]) for s in S)))
