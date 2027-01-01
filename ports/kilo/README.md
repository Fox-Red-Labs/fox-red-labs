# Kilo on the LP-MSPM0L2228: a terminal text editor in 26.9 kB of flash

> **Not in this repository:** `mspm0l2228/bench/dsflash.sh`. The steps on this page that use it will not run from a clone.

Yes. Kilo (antirez/kilo, one C file) edits a file from a terminal on the LP-MSPM0L2228's USB serial port: typing, cursor keys, delete, search (Ctrl-F), save (Ctrl-S), quit (Ctrl-Q). The image is 26.9 kB of flash (10.5 percent of 256 kB). The file lives in a 4 kB RAM file, and the heap lets a person edit a 3.3 kB file of 40-character lines or a 4.0 kB file of 80-character lines. 59 of 59 host checks pass in each of three runs at 921600 baud, and 31 of 31 in one run at 115200. When the heap runs out the editor says "Out of memory" and keeps running; no `malloc` call failed in any run. **Status: Works** (the proof is a host script playing a VT100 terminal; nobody typed at it by hand).

Upstream: [antirez/kilo](https://github.com/antirez/kilo) commit `323d93b29bd89a2cb446de90c4ed4fea1764176e` (2025-01-04), BSD-2-Clause. Raw proof logs: `logs/`.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md). 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`ls /dev/cu.usbmodem*` lists it) and `<probe serial>` or `<serial>` is the probe's serial number. Checked 2026-12-05 on an Intel Mac, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite from CCStudio 21.0.1, probe firmware 3.0.0.43, on one LP-MSPM0L2228 (Rev. A silkscreen) with nothing stacked on it.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0L2228: Cortex-M0+ at 32 MHz (SYSOSC), 256 kB flash, 32 kB RAM (`mspm0l2228/README.md`) |
| Console | UART0, PA10 TX and PA11 RX, the probe's first serial port, 8N1, 921600 baud for the proof (divider 2 and 11, 920,863 actual) or 115200 |
| Not used | LEDs, LCD, buttons |

## What is here

| Part | File |
|---|---|
| Kilo, as shipped | `third-party/kilo/` (BSD-2-Clause, `LICENSE` kept; commit 323d93b, 2025-01-04, in `PINNED.md`) |
| Kilo plus the system calls it makes, renamed by macros, and the memory check | `board/kilo_wrap.c` (includes `kilo.c`) |
| The one added line | `board/kilo.patch` (applied by `build.sh` to a copy) |
| Terminal, file and debug-command layer (read, write, open, ftruncate, getline, ioctl, time, exit) | `board/posix.c`, `board/shim/` (headers TI's C library lacks: `termios.h`, `unistd.h`, `fcntl.h`, `sys/ioctl.h`, `sys/time.h`) |
| Allocator over one static array | `board/frl_heap.c` (the Berry port's, with in-place growth added) |
| UART, SysTick, receive ring, hard-fault report; start-up | `board/board.c`, `board/main.c`, `board/kilo.syscfg` |
| Build | `build.sh` (`mac` builds upstream for the Mac) |
| Proof | `host/kilo_host.py`, `host/term.py` (the terminal), `host/three_runs.sh`; `host/rows.py` makes the results rows; `host/nopatch_limit.py` |
| Logs | `logs/` |

## Ten-minute path

Back the flash up first, as the board's `AGENTS.md` says; this build never writes the boot configuration. Needs the MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 installed ([mac-setup](../../mac-setup/README.md)); `FRL_MSPM0_SDK`, `FRL_TICLANG` and `SYSCONFIG_DIR` point the build at other folders. When one is missing, `build.sh` prints which tool it could not find and exits with 2. `dsflash.sh` builds its connection file from `PROBE_SERIAL=<your probe serial>` (or `FRL_PROBE`) and stops with a message when neither is set; `CCXML=<file>` uses your own file instead, and `DSLITE=<path>` a DSLite other than the one in CCStudio 21.0.1. The proof scripts take a lock on the probe through `tools/frl/lock.py`, so two scripts cannot flash one board at once. Only the terminal step needs pyserial (`python3 -m venv ~/venv && ~/venv/bin/pip install pyserial`).

```bash
BAUD=921600 ports/kilo/build.sh      # writes out-kilo/kilo.out, kilo.map, size.txt; BAUD defaults to 115200
mspm0l2228/bench/dsflash.sh out-kilo/kilo.out
~/venv/bin/python3 -m serial.tools.miniterm <port> 921600     # Ctrl-] quits miniterm; any VT100 terminal program at 80 by 24 works too (not tried by hand)
```

The terminal must answer Kilo's cursor-position query (all real terminals do). Keys: Ctrl-S save, Ctrl-Q quit (three more presses when unsaved), Ctrl-F find. Typing at it from a terminal program has not been tried; the proof drove it from `host/term.py`. Ctrl-Q restarts the editor on the same RAM file. The file is `notes.txt` in RAM; it survives Ctrl-Q but not a chip reset. To prove it the way this page does, set `PROBE_SERIAL=<your probe serial>` first (or `CONSOLE_PORT=<port>`):

```bash
OUT=out-9 BAUD=921600 ports/kilo/build.sh; OUT=out-1 BAUD=115200 ports/kilo/build.sh
ports/kilo/host/three_runs.sh out-9/kilo.out out-1/kilo.out ports/kilo/logs/my-run      # about 15 minutes (not timed)
```

## What changed in Kilo

One line of `kilo.c` is added, in `editorProcessKeypress`, right after the key is read (`board/kilo.patch`):

```c
    if (!kilo_mem_ok(c)) return; /* port: refuse a key the heap cannot serve */
```

Nothing else in `kilo.c` changes. `board/kilo_wrap.c` includes the system headers, renames calls with macros (`read`, `write`, `open`, `close`, `ftruncate`, `isatty`, `ioctl`, `tcgetattr`, `tcsetattr`, `fopen`, `fclose`, `getline`, `time`, `exit`, `atexit`, `signal`, `malloc`, `realloc`, `free`, `perror`, `printf`, `fprintf`, `main`), defines `SIGWINCH`, and includes `kilo.c`.

Why the line: Kilo never checks what `malloc` returns. Built without it (`NOPATCH=1`), the same heap-fill stopped answering after 124 Enters with no message (`logs/nopatch-limit.txt`). `kilo_mem_ok` checks, before each key that can allocate, that the largest free block can hold the worst case for that key plus two copies of a full screen (Kilo grows its redraw buffer by `realloc`): a character needs two copies of its line, Enter needs the row table's growth and three copies of the line, joining lines three copies of both. A refused key shows "Out of memory: key ignored, delete text or save". Cursor keys, quit and deleting inside a line are never refused. Search and save are refused only when the largest free block is too small; save then shows "Out of memory: can't save, delete some text". A file too big to load whole shows "Not saved: the file was too big to load whole" on Ctrl-S. The worst-case figures are estimates; the proof is that no `malloc` call failed in any run (the allocator counts failures).

Upstream quirks met, not changed: Home and End are returned by Kilo's key reader and then inserted as characters; Kilo's tab stops fall on columns 7, 15 and so on; a Ctrl-Q while unsaved needs four presses.

## How the system calls map

| Kilo calls | Board does |
|---|---|
| `read(0)` | waits up to 100 ms for a UART byte, then returns 0 (what raw mode with VTIME 1 does) |
| `write(1)` | UART, byte by byte, timed |
| `ioctl(TIOCGWINSZ)` | fails, so Kilo's own cursor-position fallback sends `ESC [ 999C ESC [ 999B ESC [ 6 n` and takes the size from the reply (the host script answers as an 80 by 24 terminal) |
| `tcgetattr`, `tcsetattr`, `isatty` | succeed, nothing to set |
| `fopen`, `getline`, `open`, `ftruncate`, `write`, `close` | one RAM file (4.0 kB). A save larger than that fails with "Can't save! I/O error" and the old file stays |
| `exit` (Ctrl-Q) | marks the exit on the UART, empties the heap, starts Kilo again |
| `malloc`, `realloc`, `free` | the static-array allocator |

A file kept in flash across reset was not built: it needs a flash-write routine and a erase of a sector away from the image, and the proof does not depend on it.

### Debug commands

A 0x00 byte on the UART is not a key (Kilo never sends one). The host script uses it to start a one-line command: `V` version and start-up time, `S` heap, stack and file numbers, `D` file bytes in hex, `L<hex>` replace the file (read at the next start), `W` delete the file, `X` restart the editor, `R` reset the chip, `T` and `C` timing totals and clear, `M` milliseconds and ticks.

## The proof

`host/kilo_host.py` flashes the image, then plays an 80 by 24 VT100 (`host/term.py`: it keeps the screen from the escape sequences the board sends, in a small emulator, and answers cursor-position queries). Every step is checked on the screen, and every save by the bytes the `D` command reads back.

| Group | Checks (each run) |
|---|---|
| Start | version reply, start-up time, empty-file screen, status bar width 80, help line |
| Edit | type three lines, status "(modified)", cursor position, cursor keys, insert in a line, Backspace, Enter splits a line, Backspace joins, Tab, long line scrolls sideways |
| Search | Ctrl-F prompt, match jumps the cursor, Enter leaves, no match then Esc restores the cursor |
| Save and quit | Ctrl-S message, saved bytes equal the expected bytes, "(modified)" cleared, Ctrl-Q warning, exit after four presses, the saved file reopens with the unsaved edit gone, a clean Ctrl-Q exits at once |
| Bigger files | a 60-line file opens, PageDown and PageUp, search in it, high-water mark |
| Limits | Enter pressed until the heap is full: "Out of memory" shown, more refused, cursor keys and deletes still work, Enter works again after deleting, final save equals the expected bytes; a 4,096-byte file plus one character: save refused, old file kept, editor runs; 2,048 two-byte lines: opens the part that fits, refuses to save over the file |
| Always | no hard fault, no failed `malloc`, 3 runs, a fresh flash before each |

Results: 59 of 59 in each of three runs at 921600 (`logs/run1-stdout.txt` to `run3`), 31 of 31 (the first group only) at 115200 (`logs/run-115200-stdout.txt`). The step "Home and End" is not tested because Kilo does not support them. The tab check expects Kilo's own tab stops (columns 7, 15); the "full file" check uses a 4,096-byte file and a 4,096-byte RAM file, because a 5,120-byte file cannot open whole in the heap (see Limits).

## What was measured

Flash and RAM from the linker map (`logs/size.txt`); times from the chip's 32 MHz SysTick, read inside the port; counts from the allocator.

| What | Number | Conditions |
|---|---|---|
| Flash | 26.9 kB (10.5 percent of 256 kB) | `-Os`. Kilo with the port's wrapper 8.3 kB, TI C library 7.9 kB (`sscanf` 3.3 kB, from Kilo's cursor-position reply), compiler runtime 1.9 kB, port layer 2.1 kB, allocator 1.2 kB, read-only data 2.0 kB |
| RAM | 32.0 kB of 32 kB: heap 23.8 kB, RAM file 4.0 kB, stack 3.0 kB, 1.2 kB other | stack: 1.4 kB used at most in any run (paint and scan) |
| Heap high-water mark | 13.5 kB for a 2,460-byte file (60 lines of 40 characters) | opened, one character typed, saved |
| Heap cost of a file | about 4.6 B per file byte | 40-character lines: row record 28 B, then three copies of each line (text, screen form, highlight map), each with an 8 B header |
| Largest file that opens whole and takes an edit | 3.3 kB (40-character lines); 4.0 kB (80-character lines) | the heap limits the first; the 4.0 kB RAM file the second |
| Enters until "Out of memory" | 56 on top of a 60-line file; heap 15.3 kB used, 8.5 kB free, largest free block 5.4 kB (the reserve for redraws) | `logs/run1-summary.json` |
| Start-up to ready | 110 ms | restart to first full screen, including the host's replies to two cursor-position queries |
| Key to first screen byte | 10.8 ms | Kilo builds the whole screen in memory before one `write`; same at both baud rates |
| Full-screen redraw, 921600 baud | 35.9 ms for 1.9 kB (22 lines of 70 characters) | key read to last byte out; 21.3 ms of that is the bytes on the wire |
| Full-screen redraw, 115200 baud | 183.5 ms for 1.9 kB | 168.5 ms of that is the bytes on the wire |
| Flash with DSLite | 5.7 to 6.6 s in the three runs (9.7 s for the 115200 image) | image, erase and verify; the host script's timer around DSLite |
| Board clock against the Mac's | board 0.82, 0.87 and 0.82 percent fast | `board millis` over 8 s, 3 runs; the 32 MHz oscillator is not trimmed. Row written |

Kilo redraws the whole screen on every key. At 115200 baud that is 0.18 s a key, which a person feels; at 921600 it is 36 ms. Of the 35.9 ms, 10.8 ms is before the first byte, 21.3 ms is the wire and about 4 ms is unexplained (not chased); at 115200 the split is 10.8, 168.5 and about 4.

### Size against upstream and a published port

Upstream says Kilo is "less than 1K lines of code (counted with cloc)". `kilo.c` is 1,308 lines, 983 without blank lines and comment lines, so the claim holds. The port adds 562 lines in `board/*.c` and `*.h`, plus 56 in `board/shim/`. The one published microcontroller port found, `maksimKorzh/esp32-kilo` ("Kilo text editor port to esp32 using FabGL", read 2026-12-05), gives no line, flash or RAM figures, so there is nothing to compare with; it draws on a screen through a library rather than a serial terminal.

## What it took

Kilo is a desktop editor; no editor example was found in the MSPM0 SDK 2.11.00.07. What existed: `kilo.c`, TI's C library with `snprintf`, `sscanf` and `strstr`, DriverLib's UART, and the Berry port's allocator and board layer. What was done: the terminal, file and debug layer, a wrapper that renames the system calls, a memory check, a host terminal. Problems met and their fixes:

| Problem | Fix |
|---|---|
| Hard fault at start: TI's C library sends `perror` and `printf` text to the debugger's console, which faults with no debugger | macros send them to the UART |
| Kilo's Home and End keys inserted two odd characters | upstream behavior; the proof does not use them |
| A refused key could still leave the redraw short: Kilo's redraw buffer is built by `realloc` and needs room | the check keeps two screens' worth free; the allocator grows a block in place when the block after it is free |
| Enter refused after deleting lines: the status message from the earlier refusal stayed on screen for 5 s | the proof reads the refusal counter, not the message |
| A 5,120-byte file could not open: heap needed about 4.6 B per file byte | RAM file of 4.0 kB, so the heap keeps the rest |

Verdict: it runs, from flash, with Kilo's own code on top of 562 lines of port. The memory is the limit: a file of a few kB.

We have not offered it upstream: the wrapper is a board layer, and the added line calls a function that exists only here.

## Limits

One 4,096-byte file in RAM, lost at reset. 80 by 24 screen (taken from the host terminal's reply). Home and End do not work (upstream). The editor refuses Enter and typing near the heap limit; cursor keys and deleting still work, and search and save work while a block is free. A file too big to load whole opens only its first part and refuses to save. Other terminal sizes were not tried. Nobody typed at it by hand.

## If it does not work

**Kilo shows "Out of memory: key ignored, delete text or save".** Cause: the heap cannot serve that key. Delete text or save; Enter and typing work again after deleting.

**Ctrl-S shows "Out of memory: can't save, delete some text".** Cause: the largest free block is too small for the save buffer. Delete some text, then save.

**Ctrl-S shows "Not saved: the file was too big to load whole".** Cause: the file was bigger than the heap could open, so only its first part is loaded. Nothing is written over the old file.

**Ctrl-S shows "Can't save! I/O error".** Cause: the file is larger than the 4.0 kB RAM file. The old file stays.

**Home or End types odd characters.** Cause: upstream Kilo inserts them as characters. Not changed.

**The editor stops answering after about 124 Enters, with no message.** Cause: Kilo never checks `malloc`; this is what `NOPATCH=1` builds do (`logs/nopatch-limit.txt`). The shipped build has the check.

**The proof script exits with `set PROBE_SERIAL to the XDS110 serial of your LaunchPad` (also from `dsflash.sh`), or the port does not open.** Set `PROBE_SERIAL=<serial>` or `CONSOLE_PORT=<port>`.

**`No module named 'serial'` from miniterm.** Cause: pyserial is not in the Python you ran. Use `~/venv/bin/python3` as above.

**`SYSCONFIG FAILED`, `BUILD FAILED` or `PATCH FAILED` from `build.sh`.** The script prints the last lines of the failing log (`sysconfig.log`, `build.log`, `patch.log`). `PATCH FAILED` means `board/kilo.patch` does not apply: `third-party/kilo/kilo.c` is not the pinned commit.
