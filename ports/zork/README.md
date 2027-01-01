# Zork I on the LP-MSPM0L2228: it runs from flash through a stock Z-machine interpreter

> **Not in this repository:** `mspm0l2228/bench/dsflash.sh`. The steps on this page that use it will not run from a clone.

Yes. mojozork, a 2,156-line Z-machine interpreter, plays Zork I over the LP-MSPM0L2228's USB serial port at 115200 baud and shows the score and move count on the board's six-digit segment display. The story file stays in flash; only its 11.0 kB of dynamic memory are copied to RAM. The image is 108.5 kB of flash (42 percent of 256 kB: 84.8 kB story, 23.7 kB interpreter and board layer) and 22.9 kB of the 32 kB RAM. A 376-command walkthrough that reaches 340 of 350 points gives a transcript with 0 differing lines against the unmodified interpreter run on a Mac, in each of 3 runs. A command takes 34 ms on average and 95 ms at worst, and the interpreter runs 72k Z-machine instructions a second. **Status: Works** (the display was read back through its memory registers; the glass was not watched).

Upstream: [icculus/mojozork](https://github.com/icculus/mojozork) commit `ff7e00742a00acec8e175ddefb97520fb270df2d` (2026-09-14), zlib licence, unmodified except for two alignment fixes described below; the Zork I story file is Infocom's, from [historicalsource/zork1](https://github.com/historicalsource/zork1) commit `97b7b3d68c075dd9af7da499c3e9690ada3471fd`, MIT licence. Raw proof logs: `logs/`.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md). 1 kB = 1,024 bytes. Checked 2026-12-04 on an Apple M5 Pro Mac, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite from CCStudio 21.0.1, probe firmware 3.0.0.43, on one LP-MSPM0L2228 (Rev. A silkscreen) with nothing stacked on it.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0L2228: Cortex-M0+ at 32 MHz (SYSOSC), 256 kB flash, 32 kB RAM, LCD controller (`mspm0l2228/README.md`) |
| Console | UART0, PA10 TX and PA11 RX, reaches the probe's first serial port (`<port>` below) at 115200 baud, 8N1 (`mspm0l2228/AGENTS.md`) |
| Display | Six digit positions of the LaunchPad kit's segment LCD, 4 common lines (PB24 to PB27) and 24 segment lines, from TI's `lcd_write_memory` example |

## What is here

| Part | File |
|---|---|
| mojozork source, as shipped | `third-party/mojozork/` (zlib licence, commit and hash in its `README.md`) |
| Zork I story file, as shipped | `third-party/zork1/` (MIT licence beside it, how it was checked in its `README.md`) |
| The change to mojozork | `board/mojozork-board.patch`, applied to a copy at build time; `build.sh` never edits `third-party/` |
| Board layer: UART, SysTick, stack mark, LCD | `board/board.c`, `board/board.h`, `board/zork.syscfg` |
| Main loop, status record, LCD hook | `board/zmain.inc`, `board/zboard.h` |
| Story file to a C array | `board/gen_story.py` |
| Build | `build.sh` |
| The scripted walkthrough | `scripts/walkthrough.txt` |
| Flash, play, compare, read the LCD back | `host/zork_host.py`; `host/three_runs.sh` runs it 3 times; `host/rows.py` makes the results rows; `host/savetest.py` |
| Logs, linker maps, transcripts | `logs/` |

## Ten-minute path

Back the flash up first, as `mspm0l2228/AGENTS.md` says; this build never writes the boot configuration.

1. Build (about 10 s).

```bash
ports/zork/build.sh                 # writes out-zork/zork.out, zork.map, size.txt
ports/zork/build.sh mac             # the unmodified interpreter for the Mac, used as the reference
```

You should see `flash_used=111128` and `built .../zork.out`. Options: `OPT=-O2` or `-O3` (faster, 7.8 and 17.9 kB larger), `STACK=<bytes>`, `STORY=<any version 3 story file>`.

2. Flash (18 to 26 s) with TI's DSLite.

```bash
mspm0l2228/bench/dsflash.sh out-zork/zork.out
```

3. Play. Open the console and type commands; each command is one line.

```bash
python3 -m serial.tools.miniterm <port> 115200     # pyserial; <port> is the probe's first serial port, for example /dev/cu.usbmodem plus the serial number and 1; or any terminal program
```

The board also sends one line that starts with the byte 0x01 before each prompt (score, moves, timings); a terminal shows it as a stray character. To prove it the way this page does:

```bash
OUT=out-zork ports/zork/build.sh mac
python3 ports/zork/host/zork_host.py ref out-zork/mojozork-ref third-party/zork1/zork1.z3 ports/zork/scripts/walkthrough.txt out-zork/mac
ports/zork/host/three_runs.sh out-zork/zork.out out-zork/run         # prints PASS=True three times
```

## What changed in mojozork

`board/mojozork-board.patch` adds 90 lines and changes or removes 31 of mojozork's 2,156, all behind `#ifdef FRL_BOARD`, so the same file still builds for a Mac. Everything else is in new files.

| Change | Why |
|---|---|
| Reads of the story go through `zptr(offset)`: below the header's static-memory address (0x2C12) it points into an 11,282-byte RAM copy, above it into the const array in flash. `zoff(pointer)` goes the other way. About 25 places that did `story + offset` | Dynamic memory is the only part a story writes. The rest (the dictionary, the code, the text) is read-only and stays in flash |
| `loadStory` copies the dynamic part to RAM instead of `fopen` and `malloc` | No file system |
| The checksum for `verify` reads the flash copy | The RAM copy changes during play |
| Two reads of a 16-bit word through a `uint16 *` (`opcode_call` copying a routine's local-variable defaults, `opcode_loadw`) became `memcpy` | A Cortex-M0+ faults on an unaligned word read, and these addresses are odd. Upstream is fine on a Mac, which does not fault |
| `opcode_read` takes its line from `zb_readline` (the UART) instead of `fgets` or the script file; `#script` is dropped; `#random <n>` stays | No stdin. `#random -2` seeds the generator the same way on both sides |
| `printf` becomes `zb_printf` (UART) and the stdio `main` is replaced by `board/zmain.inc` | Console on the UART |
| `updateStatusBar` calls `zb_status_changed`, which writes the score and moves to the LCD | The display |
| `opcode_save` and `opcode_restore` branch "failed" | **Not supported.** A save needs 11.0 kB for dynamic memory plus 4.0 kB of Z-stack; the RAM has about 9 kB free, and the chip has no file system. The game answers "Failed." (read from the board: `logs/savetest.txt`). A RAM slot is not an option: there is no room for it |

Not changed: the opcode table, the parser, the text decoder, the object code, the 2,048-word Z-stack, the random generator (a linear congruential one seeded by `#random`), and the `read` and `status line` logic.

### The score and the moves

For a version 3 story the status line shows the object named in global 16 (the room), the score in global 17 and the turns in global 18 (Z-machine specification 1.1, section 8.2.3; mojozork's `calculateStatusBar` reads the same three variables through `varAddress(0x10)`). The board reads the two numbers from the globals table at each prompt and writes them to the display: score on positions 1 to 3, moves on positions 4 to 6, leading zeros blank. The score is 0 to 350 and the moves 0 to 999 on a six-digit display; beyond 999 the display shows the last three digits.

## The proof

The reference is the unmodified `third-party/mojozork/mojozork.c` built for the Mac (`build.sh mac`) and run on `scripts/walkthrough.txt`. The script has 379 lines: `#random -2`, the first 365 commands of upstream's own Zork I walkthrough, 8 bad commands put in between (`frobnicate`, `asdf qwer`, `plugh the thing`, `open the frobnicator`, `go sideways`, `zzyzx`, `blorb the grue`, `examine florp`), then `score`, `inventory`, `score`, `quit` and `y`. The board plays the same lines over the UART, one at a time, waiting for the prompt each time. The board's own status records are removed and the two transcripts are compared line by line.

| Check | Result, each of 3 runs (the image was flashed fresh before each) |
|---|---|
| Transcript, 1,585 lines | 0 differing lines |
| Z-machine instructions run | 678,733 on the board and on the Mac |
| Final status line | `Score:340  Moves:369`, in the room "Forest" |
| Display after command 60 | memory decodes to ` 69 56`; the UART status line says 69 and 56 |
| Display after command 200 | `147192`; UART status 147 and 192 |
| Display after command 377 (the last) | `340369`; UART status 340 and 369 |

The display check reads the LCD memory registers over the debug probe while the game waits for a command (16 words from 0x40071140, DSLite) and decodes the six positions with TI's digit table in `host/zork_host.py`. It proves that the right segments are set in the controller's memory; it does not prove that the glass shows them. The glass was not watched. The contrast and bias were taken from TI's example unchanged.

The runs are deterministic: three runs give the same numbers to the digit shown, because the Z-machine's random numbers come from the seeded generator and the clock is the CPU's.

## What was measured

Timings come from the board's own SysTick (1 kHz) and 32 MHz down-counter, from the end of the command line to the next prompt. The UART transmit loop is included in "response" and left out of "instructions a second".

| What | Number | Conditions | Level |
|---|---|---|---|
| Flash | 108.5 kB (42.4 percent of 256 kB): story 84.8 kB, interpreter and board layer 23.7 kB | `-Os` | measured (`logs/size-Os.txt`) |
| RAM | 22.9 kB of 32 kB (71.5 percent): 11.0 kB dynamic memory, 6.9 kB other static data, 3.0 kB stack, 2.0 kB heap | the heap is not used by the walkthrough (`malloc` is called only for text longer than 512 characters) | measured (`logs/size-Os.txt`) |
| C stack high-water mark | 1.2 kB of 3.0 kB | paint and scan, read at each of 377 prompts; the deepest path is the 512-byte text buffer in `print_zscii` | measured |
| Start to first prompt | 75.5 ms (35.5 ms of it compute: copying 11.0 kB and summing 84.8 kB of flash for the checksum) | the rest is the opening text at 115200 baud | measured, 3 runs identical |
| Response per command, 376 commands | mean 34.0 ms, median 30.0 ms, worst 94.7 ms (`go up`, command 321, 2.18k instructions) | UART transmit included | measured, 3 runs identical |
| Response, compute only | mean 24.8 ms, worst 48.9 ms | transmit loop removed | measured |
| Z-machine instructions a second | 72,356, about 442 CPU cycles an instruction | 679k instructions over 9.38 s of compute | measured, 3 runs identical |

Optimisation levels, same method, one run each (the transcript matched in each):

| Build | Flash | Mean response | Instructions a second |
|---|---|---|---|
| `-Os` (the one above) | 108.5 kB | 34.0 ms | 72,356 |
| `-O2` | 116.3 kB | 31.1 ms | 82,142 |
| `-O3` | 126.5 kB | 27.7 ms | 97,230 |

At 442 cycles an instruction mojozork is far from a fast interpreter: it reads operands byte by byte, keeps its stack byte-swapped and calls each opcode through a pointer. It is still fast enough to play: a command answers in about a tenth of a second at worst, less than the time to type one.

## Checking the display by eye

Look at the six digits of the LP-MSPM0L2228's LCD while the board runs this image (it shows `340369` after the walkthrough, `0` and `0` at start); nothing to wire.

## The line

mojozork's author ships a stdio program for desktops. This project's board layer is the part with no vendor example: TI's LCD example only cycles characters through the six positions, and no game example was found in MSPM0 SDK 2.11.00.07. What existed: the LCD example (digit table, segment map, controller setup) and the UART polling calls in DriverLib. What was done: a patch of 121 lines to mojozork, a 211-line board layer (`board.c`, `board.h`, `zmain.inc`, `zboard.h`), one SysConfig file made by adding UART0 to TI's LCD example. What broke, cost and fix:

| What broke | Cost | Fix |
|---|---|---|
| A trap found before the first flash, not a board failure: upstream reads some 16-bit words through a `uint16 *` at odd addresses (a Cortex-M0+ hard-faults on that) | read the source for it; no board time lost | `memcpy` in two places (`opcode_call`, `opcode_loadw`) |

The display is read back at 3 points of the run, not at every prompt. Verdict: it runs, from flash, and plays the whole walkthrough with the same text as the unmodified interpreter.

## Limits

No save or restore (the game says "Failed."). Version 3 story files only (mojozork's own limit). The display shows score and moves, three digits each. No keyboard line editing: the host must send a whole line with a newline. Characters outside the story's alphabet are not handled differently from upstream. Backspace in a terminal is sent as a character; use the host script for exact input.
