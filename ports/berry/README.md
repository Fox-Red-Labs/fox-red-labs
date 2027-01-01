# Berry on the LP-MSPM0L2228: a scripting prompt in 126.3 kB of flash

> **Not in this repository:** `mspm0l2228/bench/dsflash.sh`. The steps on this page that use it will not run from a clone.

Yes. Berry 1.1.0 gives a `>` prompt with line editing on the LP-MSPM0L2228's USB serial port at 115200 baud, a small `board` module (`board.led`, `board.pin`, `board.millis`, `board.lcd`) and Berry's own error messages and tracebacks. The image is 126.3 kB of flash (49.3 percent of 256 kB). It leaves a 26.0 kB heap, of which 23.5 kB is free in one block right after start. `fib(25)` takes 8.29 s (1.09k CPU cycles a call) and `fib(20)` takes 0.77 s. 32 of 32 prompt and board checks pass in each of three runs, and 42 of Berry's own 58 test scripts give the same output as Berry built from the same source on a Mac; 9 more end in out of memory, and 7 differ because they need the operating system, files or a different C library (one of the 7 fails on the Mac too). **Status: Works** (the display was read back through its memory registers; the glass was not watched).

Upstream: [berry-lang/berry](https://github.com/berry-lang/berry) version 1.1.0, commit `9f6fbc97da31881e12391b1c2812bd0b33500c12` (2026-11-11), MIT. Raw proof logs: `logs/`.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md). 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`ls /dev/cu.usbmodem*` lists it) and `<probe serial>` or `<serial>` is the probe's serial number. Checked 2026-12-05 on an Intel Mac, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite from CCStudio 21.0.1, probe firmware 3.0.0.43, on one LP-MSPM0L2228 (Rev. A silkscreen) with nothing stacked on it.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0L2228: Cortex-M0+ at 32 MHz (SYSOSC), 256 kB flash, 32 kB RAM, LCD controller (`mspm0l2228/README.md`) |
| Console | UART0, PA10 TX and PA11 RX, the probe's first serial port at 115200 baud, 8N1 |
| LEDs | red PB10 (`board.led(1)`), green PB9 (`board.led(2)`) (`mspm0l2228/AGENTS.md`) |
| Display | six digit positions of the segment LCD, 4 common lines (PB24 to PB27), 24 segment lines, from TI's `lcd_write_memory` example |

## What is here

| Part | File |
|---|---|
| Berry source, as shipped | `third-party/berry/` (MIT, commit in `PINNED.md`) |
| Port file for Berry (console, no file system), module table, config | `board/be_port.c`, `board/be_modtab.c`, `board/berry_conf.h` |
| The `board` module, written the Berry way (a `coc` constant table) | `board/board_mod.c` |
| Allocator over one static array, behind Berry's allocator hooks | `board/frl_heap.c`, `board/frl_heap.h` |
| Prompt, host protocol, hard-fault report, board layer | `board/main.c`, `board/board.c`, `board/board.h` |
| Pins, clock, UART, LCD (TI's LCD example plus UART0 and two LED pins) | `board/berry.syscfg` |
| Build (runs Berry's `coc` step; `mac` builds the reference) | `build.sh` |
| Proof: flash, prompt checks, board checks, tests, out of memory | `host/berry_host.py`, `host/console.py`, `host/three_runs.sh`; `host/rows.py` makes the results rows |
| Logs, linker map, per-test results, the Mac's test output | `logs/` |

## Ten-minute path

Back the flash up first, as the board's `AGENTS.md` says; this build never writes the boot configuration. Needs the MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 installed ([mac-setup](../../mac-setup/README.md)); `FRL_MSPM0_SDK`, `FRL_TICLANG` and `SYSCONFIG_DIR` point the build at other folders. When one is missing, `build.sh` prints which tool it could not find and exits with 2. `dsflash.sh` builds its connection file from `PROBE_SERIAL=<your probe serial>` (or `FRL_PROBE`) and stops with a message when neither is set; `CCXML=<file>` uses your own file instead, and `DSLITE=<path>` a DSLite other than the one in CCStudio 21.0.1. The proof scripts take a lock on the probe through `tools/frl/lock.py`, so two scripts cannot flash one board at once. The proof scripts need `PROBE_SERIAL` (or `CONSOLE_PORT=<port>`) in the environment. Only the terminal step needs pyserial (`python3 -m venv ~/venv && ~/venv/bin/pip install pyserial`).

1. Build (a minute or less, not timed; the first step is Berry's `coc`, a Python script that writes the constant tables).

```bash
ports/berry/build.sh                # writes out-berry/berry.out, berry.map, size.txt
ports/berry/build.sh mac            # Berry from the same source, unmodified, for the Mac: out-berry/berry-ref
```

You should see `flash_used=129320` and `built .../berry.out`. Options: `OPT=-O2`, `HEAP=<bytes>`, `STACK=<bytes>` (the two must add up to 32,256 or less).

2. Flash (14 to 18 s in three runs) with TI's DSLite.

```bash
mspm0l2228/bench/dsflash.sh out-berry/berry.out
```

3. Type. Open the console; each line is one statement, and a block opens a `>>` prompt.

```bash
~/venv/bin/python3 -m serial.tools.miniterm <port> 115200     # Ctrl-] quits miniterm; or any terminal program
```

```
> 1 + 2
3
> import board
> board.lcd(1234)
1234
> board.led(1, true)
1
> def fib(n) return n < 2 ? n : fib(n-1) + fib(n-2) end
> fib(20)
6765
```

To prove it the way this page does:

```bash
OUT=out-berry ports/berry/build.sh mac
ports/berry/host/three_runs.sh out-berry/berry.out out-berry/berry-ref out-berry/mac ports/berry/logs/run
```

## The `board` module

| Call | What it does |
|---|---|
| `board.led(n [, on])` | LED n (1 red PB10, 2 green PB9). With `on` it sets the pin. Returns the pin read back through the GPIO input stage, 0 or 1. |
| `board.pin(n)` | The same pin read back, without setting it. |
| `board.millis()` | Milliseconds since start (SysTick). |
| `board.lcd(number)` | A number from 0 to 999999, right-justified on the six digits, leading zeros blank. Other numbers raise `value_error`. Returns the number. |

The module is a native module in `board/board_mod.c` with the `@const_object_info_begin` comment that `coc` turns into a read-only table, the same form as Berry's own `gc` module. The table sits in flash and takes no RAM.

## What is turned off, and what is left

Berry's `berry_conf.h` has a switch for each of these. The port's copy sets:

| Setting | Value | Why |
|---|---|---|
| `BE_USE_FILE_SYSTEM`, `BE_USE_OS_MODULE` | 0 | no file system; the `os` module needs one |
| `BE_USE_TIME_MODULE` | 0 | no wall clock on the board; `board.millis()` replaces it |
| `BE_USE_SOLIDIFY_MODULE` | 0 | writes C source to files |
| `BE_USE_BYTECODE_SAVER`, `BE_USE_BYTECODE_LOADER` | 0 | bytecode files; the script compiler stays on |
| `BE_USE_SHARED_LIB` | 0 | no dynamic loading |
| `BE_STACK_TOTAL_MAX` | 600 (was 20,000) | a Berry stack of 20,000 values is 320 kB; the heap is 26 kB |
| `BE_MAX_PARSER_DEPTH` | 8 (was 25) | the 5.5 kB C stack: see "Parser nesting and the stack" |
| allocator | `frl_malloc`, `frl_free`, `frl_realloc` | Berry's own `BE_EXPLICIT_MALLOC`, `FREE` and `REALLOC` hooks, over a static 26,624-byte array |

Left on: the `string`, `json`, `math`, `global`, `sys`, `debug`, `gc`, `introspect` and `strict` modules, classes, closures, maps, lists, ranges, exceptions, the `bytes` type, the compiler. Integers are 64-bit and reals are double precision in software, as in Berry's default. `be_filelib.c` (the file class) is left out of the build; the base library's `open()` points at a stub that raises `io_error`.

## What changed in Berry

Nothing in `src/` or `tools/`. `build.sh` copies them and runs `coc` on the copy. The port replaces three files of Berry's `default/` folder with its own (`be_port.c`, `be_modtab.c`, `berry_conf.h`) and adds `board_mod.c`, `frl_heap.c` and `main.c` (in place of `berry.c`). `be_repl.c`, Berry's own prompt loop, runs unchanged on top of a line reader written for the UART.

## The proof

The reference is Berry built from the same source for the Mac with its own Makefile and default config (`build.sh mac`).

| Check | Result, each of 3 runs (the image was flashed fresh before each) |
|---|---|
| Prompt checks: 18 groups, 103 typed lines | printed answers equal the Mac build's: 18 of 18 |
| Board checks | 14 of 14: LCD memory after `board.lcd(1234)`, `(0)`, `(50)`, `(999999)`, `(7)` decodes to `  1234`, `     0`, `    50`, `999999`, `     7`; `board.lcd(1000000)` raises; `board.led(1, true)` and `board.pin(1)` read 1, `board.led(1, false)` reads 0, LED 2 sets and reads back, `board.led(3)` raises; `board.millis()` advances about 520 ms over a 500 ms wait; out of memory ends in an error; the prompt answers afterwards |
| Berry's `tests/` folder, 58 scripts | 42 same as the Mac (output text and pass/fail), 7 differ, 9 out of memory, listed below |
| Out of memory | a loop pushing strings into a list ends with `memory error: the heap is full`; the next line, `1+1`, prints 2 |

Each test script runs after a restart of the board (the host sends a restart command first) and is streamed to the board in chunks that the board asks for, so a 22.5 kB script needs no 22.5 kB of RAM. The three runs give identical counts. The display is read back over the debug probe (16 words from 0x40071140, DSLite) and decoded with the digit table from TI's `lcd_write_memory` example, as the [mojozork port](../zork/README.md) does. **Nobody looked at the glass.** The tests that the Mac's `./berry` runs are compared on output text and on pass or fail (return code zero or not); tracebacks differ only in the file name prefix, which the host removes.

Berry's tests with a different result:

| Test | Result | Cause |
|---|---|---|
| `bytecode_corrupt.be`, `checkspace.be`, `json_advanced.be`, `module.be`, `os.be`, `time.be` | differ | they import `os` or `time`, open files, or read `sys.path()`: features this port turns off. `time.be` fails on the Mac too (its `assert` at line 17) |
| `comptr.be` | differs | the test expects `'<ptr: 0x400>'`; TI's C library prints a pointer as `'<ptr: 400>'` |
| `bytes.be`, `compiler.be`, `for.be`, `json.be`, `json_test_stack_size.be`, `list.be`, `math.be`, `short_circuit_reg.be`, `string.be` | out of memory | the 26.0 kB heap. `bytes.be` (22.5 kB of source) and `string.be` (9.8 kB) are large scripts; `for.be` is 616 bytes but recurses 200 levels, and the stack growth asks for a 4,096-byte block the fragmented heap cannot give. Each ended in an error and the next test ran. The other five were not studied one by one |

Tests that need no files or OS: 52 of the 58 (the six above that do are the ones named in the first row). Of those 52, 42 match, 9 run out of memory and 1 differs on the pointer format.

## What was measured

Timings come from `board.millis()` (1 kHz SysTick) inside the script. Flash and RAM come from the linker map.

| What | Number | Conditions | Level |
|---|---|---|---|
| Flash | 126.3 kB (49.3 percent of 256 kB) | `-Os` | measured (map file) |
| RAM | 32.0 kB of 32 kB: 26.0 kB heap, 5.5 kB stack, 509 B static data | the heap and the stack are fixed arrays | measured (map file) |
| Free heap after start | 23.5 kB largest free block of 26.0 kB; the prompt's VM holds 2.5 kB | same in 3 boots | measured |
| C stack | 5.5 kB; 4.5 kB never used after start, 212 B never used after the deepest test (`parser_robustness.be`, limit 8) | paint and scan | measured |
| `fib(20)`, 21,891 calls | 767 to 771 ms, 1.12k cycles a call | 3 runs | measured |
| `fib(23)`, 92,735 calls | 3,180 to 3,181 ms | 3 runs | measured |
| `fib(25)`, 242,785 calls | 8,292 ms, 1.09k cycles a call | 3 runs, identical to the millisecond | measured |
| 100,000 passes of `for i : 0..99999 acc += i end` | 2,902 ms, 929 cycles a pass | 3 runs | measured |
| Empty loop, 100,000 passes | 1,847 to 1,854 ms, 591 cycles a pass | 3 runs | measured |
| The 58 tests | about 17 s of board time in all | including the 9 that stopped early | measured |

### Beside the interpreters already measured in this repository

Different software on different chips: this is a scale, not a head-to-head. Berry here is on the slowest and smallest chip of the group. The Lua and uLisp figures come from the LP-MSPM33C321A (Cortex-M33, 160 MHz, flash caches on); JerryScript's from the same board and from the LP-MSPM0G3519 (Cortex-M0+, 80 MHz).

| | Berry 1.1.0 | Lua 5.4.9 | JerryScript 3.0.0 | uLisp 4.9a |
|---|---|---|---|---|
| Chip, clock | MSPM0L2228, M0+, 32 MHz | MSPM33C321A, M33, 160 MHz | MSPM0G3519, M0+, 80 MHz (and the M33) | MSPM33C321A, M33, 160 MHz |
| Flash | 126.3 kB | 146.5 kB | 298.8 kB (M33: 303.7 kB) | 85.7 kB |
| RAM | 32 kB in all (heap 26.0 kB) | 160 kB heap | 128 kB (heap 72 kB) | 22.6 kB static, 16 kB stack |
| `fib(25)` | 8,292 ms | 683 ms | 9,149 ms (M33: 3,133 ms) | not run |
| Cycles a call | 1,093 | 450 | 3,000 (M33: 2,100) | not run |
| Empty loop, cycles a pass | 591 | 79 | 880 (M33: 460) | not run |

Sources: `ports/lua/README.md` and `ports/jerryscript/README.md`. On the same Cortex-M0+ core family Berry spends about a third of the cycles a call that JerryScript does, and it takes 2.4 times Lua's cycles on the M33. Berry's own README states no flash or RAM figure. It says the interpreter is "lightweight", "ideal for use in microprocessors", and that constant objects sit in read-only code so that "the RAM usage of the interpreter is very low when it starts". The measurement agrees: 2.5 kB of heap at the prompt, with the object tables in flash.

## Check it by eye

Look at the six digits of the LP-MSPM0L2228's LCD while the board runs this image (the proof ends with `board.lcd(0)`, so it shows a lone `0`); type `board.lcd(1234)` at the prompt for `  1234`. Nothing to wire.

## What it took

Berry ships a desktop interpreter and a port template; no Berry or scripting example was found in the MSPM0 SDK 2.11.00.07 for this board, and TI's LCD example only cycles characters. What existed: Berry's `be_port.c` template, its `berry_conf.h` switches, the `coc` generator, TI's LCD example and DriverLib. What was done: a port file and prompt, a first-fit allocator, a native module, one SysConfig file (TI's LCD example plus UART0 and two pins). What broke, and the fix:

| What broke | Fix |
|---|---|
| Typed characters were lost: the echo blocks for one byte time, and the UART FIFO holds 4 bytes | an interrupt moves received bytes into a 256-byte ring |
| LED read-back always said 0: the input stage of an output pin is off | set `INENA` in the pin's IOMUX word at start |
| `tests/parser_robustness.be` crashed the chip: 100 nested `if`s overflowed the 4 kB C stack into the heap (the stacked PC from a hard-fault handler pointed at `frl_malloc`) | a hard-fault handler that prints PC and LR; 25 levels of nesting need 7 to 9.5 kB of stack depending on the construct (measured with a 12 kB stack; see "Parser nesting and the stack"), so the stack was set to 5.5 kB and `BE_MAX_PARSER_DEPTH` to 12; that depth still faulted when a script hit it (the depth is now 8) |
| After an out-of-memory test the following tests failed: Berry leaks what it was building when an allocation fails, and the heap stays fragmented | the host restarts the chip before each test (`\x01R`) |
| `be_nfunc_open` unresolved at link: the base library's `open()` lives in the file library | a stub in `be_port.c` that raises `io_error` |
| A build with depth 10 and a 4,096-byte stack faulted after a syntax error at the prompt | the same stack overflow, found 2026-12-07: see "Parser nesting and the stack" |

Verdict: it runs, from flash, with the prompt, the `board` module and 42 of Berry's 58 own tests matching the Mac exactly. What the chip lacks is room to compile large scripts or recurse deeply; the interpreter itself takes 2.5 kB at the prompt.

## Parser nesting and the stack

Measured 2026-12-07 on the LP-MSPM0L2228 with the stack painted (0xA5) and read back after each script (`host/depth_probe.py`, logs `logs/depth-*-2026-12-07.csv`; a 12 kB stack so nothing overflows while measuring). The fault is the board's small stack, not the parser logic: Berry built for the Mac with the same limit ends `parser_robustness.be` in the same refusal text.

| What | Stack bytes |
|---|---|
| Script loaded from the host, nothing nested | 1,276 (2,004 when typed at the prompt) |
| Each level of nested parentheses, list, map, `?:` or lambda | 336 |
| Each level of nested `if` block | 232 |
| Each unary `-` or `!` | 272 |
| Each nested `while` (not counted toward the limit) | 160 |
| Each nested `def` (not counted toward the limit) | 392 |
| The refusal itself (error message built at the limit) | 1,212 more than the deepest allowed level |

So the stack a limit L needs is about 336 L + 2.1 kB, whether the script is loaded from the host or typed. The first shipped limit of 12 used 6.1 kB at the refusal (measured on a 12 kB stack), 0.6 kB more than the 5.5 kB stack: a script nesting 12 parentheses (or 13 lists) overwrote the top of the heap and the chip stopped in the hard-fault handler (`pc` in `frl_malloc`, `sp` 32 bytes below the stack's low end, painted-stack free 0; `logs/depth-ship-2026-12-07.csv`). Berry's own limit of 25 used 9.5 kB for nested parentheses (`logs/depth-big-2026-12-07.csv`). A 4 kB stack with limit 10 (the earlier failing build) used 3.8 kB at 8 nested parentheses typed at the prompt and faulted at 9 (`logs/depth-d10-stack4096-typed-2026-12-07.csv`). Each extra level costs 336 bytes of heap if the stack is made larger.

The port now sets the limit to 8 (780 bytes of the 5.5 kB stack left at the refusal, measured on 11 constructs typed and loaded) and `board/frl_heap.c` fails an allocation made with less than 576 bytes of stack left, which Berry reports as a memory error: nested `def` ends that way at 11 levels instead of faulting. Nested `while` loops are not counted by Berry's parser and allocate too rarely for the guard: 22 pass, 23 to 26 end in a memory error with the stack nearly gone, 27 faults (`logs/depth-final2-2026-12-07.csv`). The three runs above were taken at limit 12. One run after the change gave 18 of 18 prompt checks, 14 of 14 board checks and 42 of Berry's tests matching a Mac build with the same limit of 8 (9 out of memory, 7 different, as before; `logs/final-run1-stdout.txt`); fib(25) took 8.30 s. Berry's own `parser_robustness.be` ends in the nesting refusal on both the board (exit code 3) and the Mac build with limit 8 (exit code 1), with the same printed text; the Mac reference for this run was built with the limit of 8, not Berry's 25.

## Limits

No file system, `os`, `time`, file loading or bytecode files. A 26.0 kB heap: scripts of a few kB and about 100 levels of recursion are the edge (200 levels of `for_rec` failed). Parser nesting is limited to 8 levels of expression or block (see "Parser nesting and the stack"); nested `while` loops are not counted and stop at about 22 (memory error), a script of 27 faults. After an out-of-memory error the heap holds 5.5 kB instead of 2.5 kB until the next reset. Ctrl-C drops the line being typed; it does not stop a running script. Arrow keys are swallowed (no history). Pointers print without `0x`.

## If it does not work

**`memory error: the heap is full`.** Cause: the script needs more than the 26.0 kB heap. The next line still works; restart the board to get the full heap back (after the error it holds 5.5 kB instead of 2.5 kB).

**Typed characters are lost.** Cause: the echo blocks for one byte time and the UART FIFO holds 4 bytes. Fixed in this build with a 256-byte receive ring; an older build or another port may still lose them.

**`board.led` always reads 0.** Cause: the input stage of an output pin is off. Fixed here by setting `INENA` in the pin's IOMUX word at start.

**The chip hard-faults on deeply nested code (the stacked PC points into `frl_malloc`).** Cause: the C stack overflowed into the heap. With depth 8 and the allocator's stack guard, nesting beyond the limit ends in `expression or block too deeply nested` (or `memory error` for nested `def`); only about 27 nested `while` loops still fault. Raise the depth only together with the stack: 336 bytes per level.

**Link error `be_nfunc_open` unresolved.** Cause: Berry's `open()` lives in the file library, which this port leaves out. `be_port.c` carries a stub that raises `io_error`; keep it when you change the config.

**The proof script exits with `set PROBE_SERIAL to the XDS110 serial of your LaunchPad` (also from `dsflash.sh`), or the console port does not open.** Set `PROBE_SERIAL=<serial>` or `CONSOLE_PORT=<port>`.

**`No module named 'serial'` from miniterm.** Cause: pyserial is not in the Python you ran. Use `~/venv/bin/python3` as above.

**`SYSCONFIG FAILED`, `COC FAILED` or `BUILD FAILED` from `build.sh`.** The script prints the last lines of the failing log (`sysconfig.log`, `coc.log`, `build.log`). `COC FAILED` is Berry's constant-table step; it needs `python3`.
