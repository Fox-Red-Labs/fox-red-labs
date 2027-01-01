# JerryScript on the LP-MSPM33C321A and LP-MSPM0G3519: runs, and how fast

Yes, on both boards. JerryScript 3.0.0 (a JavaScript engine for microcontrollers, Apache-2.0) gives a `js> ` prompt on the USB serial port of the LP-MSPM33C321A (Cortex-M33, 160 MHz) and of the LP-MSPM0G3519 (Cortex-M0+, 80 MHz). Each board passes 8 of 8 test scripts, 15 of 15 prompt checks and 8 of 8 Ctrl-C checks, and the test outputs equal the Mac build's byte for byte. The image with every ES2015+ feature takes 303.7 kB of flash on the M33 (29.7 percent of 1 MB) and 298.8 kB on the G3519 (58.4 percent of 512 kB); `fib(25)` takes 3.13 s on the M33 (Lua: 0.68 s) and 9.15 s on the G3519. Ctrl-C stops a running script, and a script that fills the heap ends in a printed `FATAL 10`, a reset and the prompt back, never a hang. To run it: fetch upstream, build, flash and open the serial port (Build and flash, below).

Upstream: [jerryscript-project/jerryscript](https://github.com/jerryscript-project/jerryscript), commit `b7069350c2e52e7dc721dfb75f067147bd79b39b` (v3.0.0 plus two commits, 2025-10-08), Apache-2.0. It is fetched, not copied: run `third-party/jerryscript/fetch.sh` once before any build. Raw proof logs are in `results/` (`tests-run1.txt`, `tests-run2-after-halt.txt`, `tests-run3-final.txt` and `g3519-tests-run3.txt` for the test scripts).

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md). 1 kB = 1,024 bytes. Checked 2026-11-20 on an Intel Mac, macOS 15.7, MSPM33 SDK 1.04.00.00, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, UniFlash 9.6.0 (DSLite) and probe firmware 3.0.0.43, on one LP-MSPM33C321A with nothing stacked on it and one LP-MSPM0G3519 (J12 and J13 on XDS).

## What is here

| Part | Where |
|---|---|
| Upstream, pinned, fetched not copied | `third-party/jerryscript/fetch.sh`, commit `b7069350c2e52e7dc721dfb75f067147bd79b39b`, `third-party/jerryscript/SOURCE.md` |
| Port functions, global functions, "run this text" (shared by the Mac and the board) | `engine.c`, `engine.h` |
| Build flags and feature profiles | `flags.sh`, `profiles/lean.profile` (`es.next` and `minimal` are upstream's) |
| Mac build and test runner | `host/run_host.sh`, `host/host_main.c` |
| Board layer and prompt (both boards) | `board/board.c` (`-DFRL_G3519` selects the Cortex-M0+ clock, UART and time base) |
| M33 build, flash | `board/jerryscript.syscfg`, `board/ddiv_fix.c`, `board/build.sh`, `board/flash.sh` |
| G3519 build (no SysConfig) | `board/build_g3519.sh`; flash it with DSLite as below |
| Tests (8 scripts with expected output) and benchmark | `tests/*.js`, `tests/*.expected`, `scripts/bench.js` |
| Board driver (holds the serial port open): `tests`, `repl`, `bench`, `peaks`, `oom`, `ctrlc` | `host/jsboard.py` |
| Prediction written before any target build | `EXPECTATION.txt` |
| Numbers | `RESULTS-ROWS.csv`, raw logs in `results/` |

Nothing in upstream is edited. The engine is `jerry-core` only; `jerry-port`, `jerry-ext` and `jerry-main` are replaced by `engine.c` (no file system, no stdio, one byte-out hook).

## Run it on the Mac

```
third-party/jerryscript/fetch.sh
ports/jerryscript/host/run_host.sh          # builds out/jerryscript/host-es.next/jshost, runs the 8 tests
ports/jerryscript/host/run_host.sh file.js  # one file
```

The host build uses the same sources, defines (`flags.sh`), heap size and glue as the board image. Expect `host es.next: 8 passed, 0 failed`. `PROFILE=lean` passes 7 of 8; `08_es2015` differs on its last line, which prints the types of BigInt, Proxy and Reflect.

## Build and flash

```
ports/jerryscript/board/build.sh             # out/jerryscript/board-es.next/jerryscript.out, size.txt (about 15 s)
ports/jerryscript/board/flash.sh <probe serial>
```

You should see `flash_used=310976` and `built .../jerryscript.out`. Options: `PROFILE=lean`, `VM_HALT=0` (no Ctrl-C hook), `HEAP_KB=<kB>` (default 160), `OPT=-Os`, `STACK=<bytes>` (24,576), `STACK_LIMIT_KB` (20). Save the board's flash first (`mspm33c321a/AGENTS.md`, "Start here"; read each range twice and compare). `flash.sh` runs the image preflight, then DSLite; it never uses OpenOCD.

LP-MSPM0G3519:

```
ports/jerryscript/board/build_g3519.sh       # out/jerryscript/board-g3519-es.next/jerryscript.out, size.txt
python3 tools/preflight_image.py mspm0g3519 out/jerryscript/board-g3519-es.next/jerryscript.out
<DSLite> flash -c <ccxml for that probe> -e -f -v <jerryscript.out>   # -e erases the flash before writing
```

You should see `flash_used=305928`. Options: `HEAP_KB` (72), `STACK` (30,720), `STACK_LIMIT_KB` (26), `DDIV_FIX=0`. The serial port is the probe's first one, with jumpers J12 and J13 on XDS. Save the board's flash first: DSLite `memory` reads of main flash (0x0, 131k words), data flash (0x41D00000) and NONMAIN (0x41C00000), each twice and compared.

## Talk to it

Open the probe's first serial port (`<port>`) at 115200, 8N1, from a program that holds the port open.

| Input | What happens |
|---|---|
| A line, then Enter | Run as a script; the value is printed unless it is `undefined`. Backspace edits, Ctrl-C clears the line. Ctrl-C while the script runs stops it (see below). |
| Ctrl-E, text, Ctrl-D | Paste mode: everything up to Ctrl-D runs as one script, then `ok` is printed. Needed for anything over one line (each typed line is its own script). 12 kB limit. |
| `print(...)`, `gc()`, `heap()`, `cycles()`, `millis()`, `reset()` | `heap()` returns `[bytes in use, peak bytes in use, heap size]`; `cycles()` reads the CPU cycle counter; `reset()` restarts the chip. |

An uncaught error prints `Uncaught <Error>: <message>` and the prompt returns. `python3 host/jsboard.py <port> tests|repl|bench|peaks|oom|ctrlc` runs the checks and the benchmark (`--heap <bytes>` tells `repl` the heap size the image reports: 163,832 on the M33, 73,720 on the G3519).

**Ctrl-C.** Byte 0x03 on the UART while a script runs makes the next check of JerryScript's VM halt callback (`jerry_halt_handler`, build switch `JERRY_VM_HALT=1`) throw `Aborted (Ctrl-C)`; the prompt prints `Uncaught Aborted (Ctrl-C)` and returns within 0.11 s, with globals kept. The VM calls the callback on every 32nd backward jump and whenever an exception is caught, so a recursion with no loop in it is not interruptible (the reset button is the way out). The flag stays set until the next script starts, so a `try`/`catch` cannot swallow the stop.

**Heap exhausted.** The engine retries after a collection, then calls `jerry_port_fatal`: the board prints `FATAL 10` (out of memory), resets and shows its banner and prompt. It is not a catchable JavaScript error, and the script's data is lost.

## Results

Conditions: JerryScript es.next profile (everything on) with the Ctrl-C hook, TI Arm Clang `-Os`, doubles in software. M33: 160 MHz, both flash caches on as TI's clock setup leaves them, 160 kB heap. G3519: 80 MHz, 2 flash wait states, 72 kB heap, `board/ddiv_fix.c` linked. Timings are read inside the engine with a cycle count after two full collections, with a board reset before each of 3 runs; the runs agree within 0.001 percent (the G3519 has no DWT counter, so its count is the 1 kHz SysTick plus its down-counter). Rows are in `RESULTS-ROWS.csv`; raw logs in `results/`.

| What | LP-MSPM33C321A | LP-MSPM0G3519 | Note |
|---|---|---|---|
| Flash, es.next | 303.7 kB | 298.8 kB | linker map |
| Flash, lean profile | 275.8 kB | not built | M33 lean built before the hook, not flashed |
| Flash, minimal profile | not built | not built | upstream does not compile it at this commit (PORTING-NOTES.md) |
| RAM | 199.8 kB of 256 kB | 117.9 kB of 128 kB | M33: heap 163,832, stack 24,576, other about 16 kB. G3519: heap 73,720, stack 30,720, other about 16 kB |
| Heap in use after start | 688 B (peak 904 B) | 688 B (peak 904 B) | |
| Heap peak in the tests | 10.8 kB (typed arrays) | 10.8 kB | each from a fresh reset |
| Tests, board / Mac | 8 of 8 / 8 of 8 | 8 of 8 / 8 of 8 | byte-compared |
| Prompt checks | 15 of 15 | 15 of 15 | |
| Ctrl-C checks | 8 of 8 | 8 of 8 | prompt back within 0.11 s |
| Heap exhausted | `FATAL 10`, reset, prompt back | same | last progress print 149.4 kB in use (M33) and 38.1 kB (G3519, next print would exceed its heap) |
| `5 / 0`, `0 / 0` | Infinity, NaN | Infinity, NaN | both need `board/ddiv_fix.c` |
| Recursion depth | 111 frames (98 with three arguments) at a 20 kB stack limit | 118 (107) at 26 kB | then a catchable `RangeError` |
| `fib(25)`, 242,785 calls | 3,133 ms, 2.1k cycles a call | 9,149 ms, 3.0k cycles a call | 3 runs |
| `fib(23)`, 57,313 calls | 741 ms | 2,147 ms | |
| 100,000 array pushes | 2,537 ms | 7,210 ms | fresh array every 1,000 |
| 20,000 string concatenations with numbers, join of 500 | 817 ms | 2,643 ms | |
| 100,000 passes multiply, add, divide on doubles | 3,267 ms, 5.2k cycles a pass | 9,023 ms, 7.2k cycles a pass | soft double |
| 20,000 `Math.sin` plus `Math.sqrt` | 1,734 ms | 5,073 ms | |
| Empty loop, 200,000 passes | 460 cycles a pass | 880 cycles a pass | |
| One `gc()`, 200 small arrays live | 4.4 ms | 14.5 ms | |

The G3519 takes about 2.9 times the M33's time on the call, push and float workloads: half the clock, and 1.45 times the cycles a call (Thumb-1 code, no hardware divide, no caches). The empty loop costs 1.9 times the cycles.

**What the Ctrl-C hook costs (M33, 3 runs each, hook off against on).** `fib(25)` 3,166 ms against 3,133 ms (-1.0 percent), 100,000 array pushes 2,496 ms against 2,537 ms (+1.6 percent), the empty loop 311 against 460 cycles a pass (+48 percent: a counter step and a compare on every backward jump, with nothing else in the loop). Flash grows by 272 B. Not measured on the G3519.

### Beside the interpreters already measured on this board

Different software, so this is a scale, not a head-to-head. Same workloads as `ports/lua/scripts/bench.lua`; the rows are in `data/results/mspm33c321a.csv` (Lua, `ports/lua/README.md`; MicroPython, `ports/micropython/zephyr-mspm33c321a/README.md`; uLisp, `ports/ulisp/RESULTS-ROWS-wave6.csv`).

| | JerryScript | Lua 5.4.9 | uLisp 4.9a | MicroPython 1.29 |
|---|---|---|---|---|
| Flash | 303.7 kB | 146.5 kB | 85.7 kB | 292.3 kB (on Zephyr) |
| `fib(25)` | 3,133 ms | 683 ms | not run | not run |
| `fib(23)` | 741 ms | 167 ms | 1,700 ms | not run |
| Array or table push, 100,000 | 2,537 ms | 1,169 ms | not run | not run |
| String test | 817 ms | 4,677 ms | not run | not run |
| Float loop, 100,000 | 3,267 ms | 1,580 ms | not run | not run |
| Empty loop, cycles a pass | 460 | 79 | not run | 453 (caches on) |
| One collection | 4.4 ms | 3.5 ms | 0.46 ms | not run |

JerryScript is 4.6 times slower than Lua on calls and 5.8 times on the empty loop, and 2.3 times faster than uLisp on `fib(23)`. It beats Lua on the string test by 5.7 times; the likely reason is that Lua's number-to-text goes through a 15k-cycle C-library call (`ports/lua/README.md`) and JerryScript's does not, but that was not measured here (`tostring_20k` takes 216.9 ms, about 1.7k cycles a conversion). Method differences: MicroPython's 453 came from switching both caches on at its prompt; its stock image runs with them off.

### Where the size and speed come from

The flash is the es.next profile carrying every ES2015+ built-in (the lean profile saves only 28 kB). No profile was taken, so the cost of calls and loop passes is not attributed to anything.

## What was checked and what was not

- Checked on both boards: the 8 test scripts and 15 prompt checks (language basics, closures, JSON, RegExp, typed arrays and DataView, exceptions including a stack overflow caught as `RangeError`, a script that allocates about 860 kB through the heap, classes, destructuring, generators, Map and Set, Symbol, Promise jobs); 8 Ctrl-C checks (an endless loop, a loop with calls in paste mode, a loop with `try`/`catch` in its body, an idle Ctrl-C, a stale one before the next script); the heap-exhausted path (`FATAL 10`, reset, prompt back, next line runs); `5 / 0`, `0 / 0`, `-5 / 0` on the G3519 and the M33.
- Checked on the Mac: the same tests with expected output; the expected files were written by hand and the Mac output matched them (8 of 8; the lean profile 7 of 8, `08_es2015` differs on its last line as expected).
- G3519 left as found: its flash was saved before the first write (main flash, data flash and NONMAIN, each read twice and identical) and written back with DSLite, which verified. A later read-back of main flash differs from the save in 28 bytes at 0x70770 to 0x7078B (blank in the save): the restored program wrote there after it restarted. Data flash and NONMAIN read back equal.
- Not checked: Ctrl-C during a recursion with no loop (no backward jump, so it cannot be stopped); the hook's cost on the G3519; the `lean` image on either board; the `minimal` profile at all; a catchable out-of-memory error (the engine's choice is fatal); the LED; Unicode input over the serial line beyond ASCII; heaps other than 160 kB (M33) and 72 kB (G3519).

## Licence

JerryScript is Apache-2.0 (`third-party/jerryscript/upstream/LICENSE`). The other files in this folder are this repository's own.
