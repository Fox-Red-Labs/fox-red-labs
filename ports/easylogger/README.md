# EasyLogger on the LP-MSPM0L1306

Yes. EasyLogger, the small C logging library, runs on the LP-MSPM0L1306 LaunchPad development kit (Cortex-M0+, 32 MHz, 64 kB flash, 4 kB RAM) once it is configured down from its defaults: **257 of 257 checks passed in each of 3 runs**, and the board's output equals the same console built for the Mac, line for line (1,787 lines in 222 commands). The shipped configuration needs **12.2 kB of flash and 1.8 kB of RAM** for a program that logs; upstream's default configuration needs 12.5 kB of RAM and does not link. A log call that the level filter drops costs about 145 CPU cycles; a printed 48-byte line costs 23k cycles (718 us), 73 percent of it the wire at 921,600 baud. The longest time the output lock kept interrupts masked was **122k cycles (3.8 ms)** for a 256-byte line.

```text
board: EasyLogger 2.2.99, line buffer 256, colour 1, tag max 30, keyword max 16, 5 per-tag levels, mode direct
257/257 checks passed                 (run 1 of 3; logs/run1.txt, run2.txt, run3.txt)
EASYLOGGER CHECK: PASS
1787 lines identical in 222 of 222 commands; 0 commands differ      (logs/compare-run1.txt, board against the Mac)
```

Terms: [vocab](../../docs/vocab.md) and the [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md). **EasyLogger** is armink's logging library: a log call names a level (assert, error, warn, info, debug, verbose) and a tag, and the library builds one line with chosen fields and hands it to a port function that the user writes. **Masked** means the CPU is told to ignore interrupts. 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it) and `<probe serial>` or `<serial>` is the probe's serial number. Checked 2026-12-05 on macOS 26.5 (Apple silicon) with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0.

## What it does

Upstream's source is used as it is (`third-party/easylogger/`, commit `05505ca`, [PINNED.md](../../third-party/easylogger/PINNED.md); MIT licence from its own `LICENSE` file). Three files are ours:

- `board/elog_cfg.h`: EasyLogger's configuration header. It is found before upstream's `inc/elog_cfg.h` because `build.sh` puts `board/` first on the include path, so upstream's file is not edited. Every value is upstream's default unless a `-DEL_...` switch changes it; the switches are the rungs of the size ladder.
- `board/elog_port.c`: the port. **Output** is UART0, PA8 transmit, 921,600 baud 8N1, the probe's serial port ending in 1, blocking one byte at a time. **Lock** masks all interrupts (PRIMASK), nests, and remembers the longest masked time in CPU cycles. **Time** is the count of a 1 ms TIMG0 interrupt as eight digits. **Process and thread names** are empty strings and their format fields stay off.
- `board/main.c`, `board/l1306.syscfg`: start-up, the TIMG0 tick and SysTick as a free-running cycle counter.

The test image also holds `app/console.c`, a command console on the same UART. A command line in (`E 3 tagA hello`, `L 3 200`, `H 16 40`, `F 2`, `FT tagA`, `FK word`, `FL tagB 1`, `FMT 3 07`, `CLR 0`, `OUT 0`, `LOCK 0`, `BURST 300 150 3`, `TIME`, `STACK`) produces log lines and control lines that start with `#`. The same console, compiled with `host/mac_port.c`, runs on the Mac: output to stdout, the lock blocks `SIGALRM`, and `SIGALRM` every millisecond stands in for the timer interrupt.

## Build and run

```bash
cd ports/easylogger
bash build.sh                                   # out/test/easylogger.out (board) and out/test/host_ref (Mac), about 15 s
python3 host/ladder.py                          # the size ladder, writes logs/size.txt (about 3 minutes)
python3 tools/frl/frl.py backup --board mspm0l1306 --probe <serial>
python3 tools/frl/frl.py flash  --board mspm0l1306 --image ports/easylogger/out/test/easylogger.out --probe <serial>
python3 host/easylogger_test.py --mac --log logs/mac                                   # the Mac reference
venv/bin/python3 host/easylogger_test.py --port <port> --log logs/run1   # needs pyserial
python3 host/easylogger_test.py --compare logs/run1.transcript logs/mac.transcript
venv/bin/python3 host/clock_check.py --port <port> --log logs/clock    # 5.5 minutes
```

`host/run_all.sh` does the Mac run, the three board runs, the comparison and the clock check in one go; `host/run_modes.sh` repeats the test on the two other output modes. The other two images are built with `APP=test RUNG=test-buf CFX="-DEL_LINE_BUF=256 -DEL_MODE_BUF -DEL_RING=512" bash build.sh` and the same with `test-async` and `-DEL_MODE_ASYNC`.

## The size ladder

The question is RAM: upstream's defaults assume kilobytes of line buffer and ring buffer. `host/ladder.py` builds the smallest program that uses the library (six levels, a hex dump, the UART port, a tick-count time stamp) under each configuration. Flash and RAM are the linker map's `FLASH` and `SRAM` used columns; RAM includes a 1,280-byte stack reservation (see "Stack" below). The chip has 65,528 bytes (64 kB) of usable flash and 4,096 bytes (4 kB) of RAM. The full table, with the switches, is `logs/size.txt`; per-source figures are `logs/size-breakdown.txt`.

| Rung | Flash | RAM | Static RAM | Fits 4 kB |
|---|--:|--:|--:|---|
| upstream's `elog_cfg.h` (1 kB line buffer, async ring 10 kB), thread switch off | 13,264 | 12,848 | 11,568 | no |
| async mode removed (buffered ring 10 kB stays) | 12,728 | 12,841 | 11,561 | no |
| direct output, line buffer 1 kB | 12,480 | 2,596 | 1,316 | yes |
| line buffer 512 B | 12,472 | 2,084 | 804 | yes |
| **line buffer 256 B (shipped)** | **12,464** | **1,828** | **548** | **yes** |
| line buffer 128 B | 12,456 | 1,700 | 420 | yes |
| line buffer 64 B | 12,456 | 1,636 | 356 | yes |
| shipped, assert off | 11,640 | 1,824 | 544 | yes |
| shipped, colour off | 12,304 | 1,828 | 548 | yes |
| shipped, file, function and line fields compiled out | 12,304 | 1,828 | 548 | yes |
| shipped, compile-time level INFO | 12,384 | 1,828 | 548 | yes |
| shipped, tag length 12, keyword length 8, 2 per-tag levels | 12,480 | 1,668 | 388 | yes |
| shipped, buffered mode, 512 B buffer | 12,712 | 2,345 | 1,065 | yes |
| shipped, asynchronous mode (no thread), 512 B ring | 13,240 | 2,352 | 1,072 | yes |
| every shrinking setting at once, 128 B line | 11,312 | 1,536 | 256 | yes |

What the ladder says:

- **The two rings are what does not fit.** Upstream configures an asynchronous ring and a buffered ring of 10 lines each (10,240 B (10 kB)); the linker drops the buffered one when async is on, so the default is 11.3 kB of static RAM. Direct output, where each line goes straight to the port, removes both. The line buffer is then the only large item and each halving of it saves exactly that much RAM.
- **Flash is not EasyLogger's.** In the shipped program 7.9 kB of the 12.2 kB is TI's C library (`vsnprintf`, 4.7 kB of it in the floating-point-capable `_printfi`) and the soft-float helpers it pulls in; EasyLogger (`elog.c`, `elog_utils.c`) and the port are 3 kB. None of the shrinking settings changes that much: assert off saves 0.8 kB (its message strings), colour 0.2 kB, the file/function/line fields 0.2 kB. Replacing `vsnprintf` with a smaller one is the one change that would matter and it is not done here.
- **A compile-time level of INFO** removes the debug and verbose calls from the program (80 bytes here, since the ladder program has one of each); it also removes them from the runtime filter's reach.

**Rung shipped: direct output, 256-byte line buffer, everything else at upstream's defaults** (colour, assert, all fields, 30-character tags, 16-character keywords, 5 per-tag levels, verbose compile-time level). Flash 12,464 B (12.2 kB), RAM 1,828 B (1.8 kB) (548 static plus the stack reservation). What a user gives up against upstream's defaults: lines longer than 256 bytes are cut (upstream's 1,024), and there is no asynchronous or buffered output, so a log call waits for the wire (below). Nothing is given up in filtering, formats or the hex dump.

The test image, which also holds the console and the timing hooks, is 17,680 B (17.3 kB) of flash and 1,944 B (1.9 kB) of RAM (664 static plus the stack reservation).

### The other two output modes

Both ran the full test on the board.

| Mode | Result | Longest interrupts-masked time | One printed 48 B line |
|---|---|--:|--:|
| direct (shipped) | 257 of 257, 3 runs | 122k cycles (3.8 ms) | 23k cycles |
| buffered, 512 B buffer | 257 of 257, 1 run, output identical to the Mac's | 100k cycles (3.1 ms), when a full buffer is written out | 4.61k cycles |
| asynchronous, 512 B ring, drained by the main loop | 255 of 257, 1 run | 24.5k cycles (0.77 ms) | 4.67k cycles |

Asynchronous mode works without a thread: `elog_async_output_notice()` is left empty and the main loop calls `elog_async_get_line_log()` and sends what it gets. The two checks it failed are the burst in which the interrupt logs a 57-byte line every millisecond next to the main loop (about 114 bytes a millisecond offered, against 92 bytes a millisecond the wire carries): the ring fills and the library drops whole lines, 130 of 600 here, none torn. Direct mode throttles the logging code instead and lost none. That is the choice: a direct call blocks for the wire time and keeps interrupts masked while it does; an asynchronous call returns in about 4.7k cycles and loses lines when the logging outruns the wire.

## What was checked

`host/easylogger_test.py` builds each expected line from EasyLogger's documented format and from the configuration the board reports (`CFG`), then compares it with the captured line. Nothing is copied from the library's own output. 257 checks per run:

| Section | Checks | What |
|---|--:|---|
| 1 | 12 | All six levels with each level's default fields, colour on and colour off |
| 2 | 114 | 19 field masks (each field alone and in combination, including the empty process and thread fields) at each of 6 levels |
| 3 | 5 | A time stamp lies between two `TICKS` readings, so it comes from the timer tick |
| 4 | 27 | Global level filter 0 to 5; tag filter (substring match, empty filter); keyword filter (whole line, tag included, cut at 16 characters); per-tag level (silent, level 2, level 4, remove, the sixth tag that does not fit in 5 slots) |
| 5 | 25 | Hex dump of 64 bytes the host knows, widths 8, 16 and 32, 1 to 64 bytes, and the tag and level filters on the dump |
| 6 | 56 | A message sweeping across the 256-byte buffer's edge at four levels and field sets, colour on and off: the line is cut where the library cuts it |
| 7 | 4 | `elog_raw` text unchanged; output disabled at run time (no log, hex or raw line gets out) and enabled again |
| 8 | 12 | Bursts: 300 numbered lines from the main loop with 150 from the timer interrupt every 3 ms, again every 2 ms, and 300 every 1 ms; every line whole, every number once, the two sources really interleave (290 to 300 switches); and a control with the lock switched off, which must damage lines |
| 9 | 2 | The configuration line; the timing table is complete |

Three runs on the board: 257, 257, 257 passed. Sections 1 to 7 on the Mac: 254 of 254 (the Mac has no interrupt interleave check or lock-off control).

Board against Mac: the same command sequence on both; time stamps masked; the burst compared as a set of lines. 1,787 lines in 222 commands were identical.

**With the lock switched off, the same burst is damaged**: 372, 448 and 390 lines torn or missing in the three runs, so the lock is what holds the lines whole. In the shipped port the lock is `PRIMASK`; an interrupt logging while the main loop is inside a log call is held off until the call ends.

### How the burst and timing checks are built

- **Bursts.** A burst line is 57 bytes: its formatting and its wire time take about a millisecond, so a 1 ms interrupt never leaves the CPU to the main loop. The primary bursts are 300 main-loop lines with 150 from the timer interrupt every 3 ms and every 2 ms (290 to 300 switches between sources). The 1 ms burst stays as a stress case. A check requires at least 20 switches between sources on the board, and the lock-off control uses the 3 ms burst (372 to 448 damaged lines).
- **Per-tag timing rows.** The silent per-tag level is level 0, which is assert, so assert lines still print under it; the `taglevel` timing table has no assert row (34 rows).
- **Stack reservation.** 1.25 kB, set from the painted-stack peak (1.1 kB, below).

## Numbers

All are rows in `RESULTS-ROWS.csv` (`port_flash_bytes`, `port_ram_bytes`) and `RESULTS-ROWS-NEW-IDS.csv`. CPU 32 MHz, one flash wait state, UART 921,600 baud (10.85 us a byte, 347 CPU cycles a byte).

### Time for one log call

`host/easylogger_test.py` runs `TIME` on the console: 16 calls with SysTick around them; the printed row is 4 calls. Cycles per call, run 1 (runs 2 and 3 within 2 percent); each row is the six levels, assert to verbose.

| Call | Cycles | Time |
|---|--:|--:|
| Output disabled | 135 to 140 | 4.3 us |
| Dropped by the global level (error to verbose) | 140 to 147 | 4.5 us |
| Dropped by a tag filter that does not match | 468 to 473 | 14.7 us |
| Dropped by the per-tag level (takes the lock) | 357 to 366 | 11.3 us |
| Dropped by a keyword that is not in the line (the line is built first) | 4,858 error to info; 9,785 to 9,792 debug and verbose (they add file, function and line); 11,426 assert | 152 us to 357 us |
| Printed, 48-byte error, warn or info line | 22,973 to 22,987 | 718 us (wire 521 us) |
| Printed, 64-byte debug or verbose line | 33,853 to 33,855 | 1,058 us (wire 693 us) |
| Printed, 75-byte assert line | 39,558 | 1,236 us (wire 813 us) |

Printing is mostly wire time: 347 cycles a byte. What is left after the wire, about 6.3k cycles for the 48-byte line, is the formatting. In buffered and asynchronous modes the same call returns in about 4.6k cycles because the line goes to a buffer. The 1,000 to 1.5k-cycle figures the Mac console prints for the same table are nanoseconds and do not compare.

### Interrupts masked by the lock

The port records, from SysTick, the longest stretch between the outermost lock and its unlock. After the tests had run: **122,347 to 122k cycles (3.82 ms) over three runs**, measured on a 256-byte line that is cut at the buffer's edge (88.9k cycles of that is the wire for 256 bytes; the rest is formatting a 246-character message). A typical 48-byte line holds the lock about 23k cycles (0.7 ms). Direct mode holds interrupts off for the wire time because `elog_port_output()` runs inside the lock; the longest line sets the worst case, and the 1 ms timer tick loses a count when a line holds the lock longer than 1 ms (any line over about 90 bytes). Asynchronous mode holds it 24.5k cycles (0.77 ms) for the same line.

### Stack

The stack is painted with 0xA5 and read back (`STACK`, reset by `STACKRESET`). Logging from the main loop alone (every level, the longest line, a 64-byte hex dump, raw, a keyword filter, through the console): **956 bytes**. With the timer interrupt also logging while the main loop is inside a log call (the bursts): **1,084 to 1,132 bytes (1.1 kB)** over the three runs. With the lock switched off an interrupt can nest inside the main loop's `vsnprintf`; with a 3,072-byte reservation that read 1,868 bytes (1.8 kB) (`logs/stack-probe-3072.txt`), and with 1.25 kB it saturates. TI's `vsnprintf` is the deep call. The 1,024-byte stack reservation that earlier ports on this board use is **not enough** for EasyLogger; the image reserves 1.25 kB. The chip's 4 kB leaves room: the shipped program is 1,828 bytes (1.8 kB) of RAM in all.

### Against upstream's claim

Upstream's README says "ROM<1.6K, RAM<0.3K" (the first line of `third-party/easylogger/README-upstream.md`, in Chinese; no build, compiler or configuration is named). On this chip at `-Os`: `elog.c` and `elog_utils.c` are 2,770 bytes (2.7 kB) of flash, 1.7 times the claim (the Cortex-M0+ has no 32-bit Thumb-2 instructions, and the claim names no target); with the 128-byte-line configuration their static RAM is 376 B, and the object itself (without its line buffer) is 248 B, under the claim. Both claims leave out the C library's `vsnprintf`, which is 4 to 5 times the library on this chip.

### Clock

The 1 ms tick counts 0.554 percent too fast against the Mac's monotonic clock: a straight-line fit over 109 exchanges in a 327.9-second window gives a slope of 1.005538 (`logs/clock.json`; residual 1.0 ms RMS, the window longer than the 5 minutes required, nothing else running on the board). The factory-trimmed oscillator was measured 0.5 percent fast on this bench before (`mspm0l1306/README.md`); the data sheet allows plus or minus 1.2 percent. This is more than the 0.1 percent that makes a row necessary, so it has one. Log time stamps inherit it: a stamp of 1,000 means 0.9945 s.

### Expectation against measurement

`EXPECTATION.txt` was written after the size ladder (so its sizes were known) and before the first run on the board. Right: the default configuration does not fit; flash and static RAM of the shipped rung; the clock disagreement above 0.1 percent; filtered-call cycles (dropped by level 140 to 147, expected 30 to 80: too low an estimate); the printed line (23,000 against 25,000 to 32,000: under). Wrong: the longest masked time is 122k cycles, not 89,000 (it adds the formatting to the wire time); the stack is 956 to 1,132 bytes (1.1 kB), not 350 to 550 (the C library's `vsnprintf` is deeper than assumed); the check count is 257, not 253.

## Problems met

- **A 1,024-byte stack reservation is too small** (above). The linker's reservation sits at the top of RAM, and RAM below it is free, so an overflow into the free gap is silent until something else is placed there. Paint the stack and read it back to find the real peak.
- **Upstream's `ELOG_ASYNC_OUTPUT_USING_PTHREAD` default needs `pthread.h`**; the configuration header here never defines it. Without it the async mode needs the application to provide `elog_async_output_notice()` and drain the ring; both are in `board/elog_port.c` and `app/console.c`.
- **`elog_port_deinit()` must exist**: `elog_deinit()` calls it though upstream's port template does not declare one. Defined as empty.
- **Nothing in upstream is changed.** The flash plugin (`plugins/flash`) needs EasyFlash, which is not in this tree (FlashDB, the same author's later library in `ports/armink-libs/`, has a different API), and the file plugin needs a file system, so neither was tried.

Observed library behaviour a user should know (all in the checks): the per-tag "silent" level is level 0, so assert lines still print; the keyword filter searches the whole formatted line including the tag field; a keyword or tag longer than the configured length is silently cut; the hex dump is always `D/HEX`, takes no colour and no format fields, and is filtered by the tag filter against its name; the colour end sign's room (4 bytes) is reserved at the cut even when colour is off at run time, so a cut line is N-5 characters plus the end sign and newline.

## The line

Upstream ships a port template (`easylogger/port/elog_port.c`) and demos for other platforms; none for this chip was found there. The port is the template's six functions, about 60 lines, plus one for async mode. It needed one added function (`elog_port_deinit`) and no change to the core. The cost is the C library's `vsnprintf` in flash and stack, not the library. Verdict: EasyLogger is a good fit for this chip when the line buffer is cut to 256 bytes or less and output is direct; if logging happens in interrupts at a rate near the wire speed, use the asynchronous mode with a ring sized for the burst.

Upstream would take a demo folder for this chip as a pull request; there is nothing to change in the core.

## Limits

One board, one Mac; 921,600 baud; plain C library printf; the timing is for one call at a time with the UART as the only consumer; the 1 ms tick loses counts when the lock is held longer than a millisecond, which the tick check does not exercise (nothing logs in its window); a flash plugin is untried.
