# PikaPython on the LP-MSPM0L1306: bytecode only fits, the prompt does not

**Status: partial.** PikaPython's README says it "runs with only 4KB of RAM" and "everywhere with RAM >= 4kB and FLASH >= 64kB". The LP-MSPM0L1306 LaunchPad development kit has 64 kB of flash (65,528 B (64.0 kB) usable) and 4 kB of RAM. The on-board Python prompt does not fit: the smallest configuration links to **76,824 B (75.0 kB)** of code and constants, 11,296 B (11.0 kB) over. Compiling the Python to bytecode on the Mac and leaving the parser and prompt out does fit: **62,984 B (61.5 kB)** of flash, with a 1,552 B (1.5 kB) stack and a 2,048 B (2.0 kB) heap in the 4,096 B (4.0 kB) of RAM. On the board, **6 of 7** test programs print what CPython prints, in each of 3 runs. It is a very small subset: a function that calls itself (the second level runs out of heap), a list literal, a try/except and the string test (`t_str`) each fail, and a 10,000-pass `while` loop takes 5.7 s. Re-measured 2026-12-06 on macOS 26.5.1 (Apple silicon) with TI Arm Clang 5.1.1.LTS (CCStudio 21.0.1), MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, rustc 1.100.1.

## Does PikaPython run on the MSPM0L1306?

Only as precompiled bytecode. That image is 62,984 B (61.5 kB) of the 65,528 B (64.0 kB) of flash, and 6 of 7 test programs match CPython in each of 3 runs. The on-board prompt does not fit: its smallest configuration is 76,824 B (75.0 kB), 11,296 B (11.0 kB) over.

Upstream: `https://github.com/pikasTech/PikaPython` commit `99ea8246ccaa3cc0b444df6f921efa574e914ec9` (master, 2026-09-11, `PikaVersion.h` 1.14.0; no release tags), MIT. `third-party/pikapython/` holds the kernel `src/`, the standard-library files (`lib/PikaStdLib/`), the pre-compiler sources (`compiler/`), the generated C binding for our two modules (`api/`) and the LICENSE.

## What is on the board

The bytecode image, flashed and run. A runner in `board/main.c` waits on UART0 (921,600 baud, the probe's first serial port) for a program name, runs that program's precompiled bytecode in a fresh root object, frees the object, and prints `@@END` with the run time, the heap peak, bytes not freed and the stack peak. The Python source of each program is in `board/py/`; the host compiles it with upstream's pre-compiler into the image. No parser, shell, prompt or module library is linked in.

## How upstream's bytecode-only mode works (from its source)

- The pre-compiler is two parts: a Rust library (`compiler/`, makes the C binding files from `.pyi` interface files) linked into a C program (`compiler/bytecodegen_main.c`, with the kernel) that compiles `main.py` and every module it imports to `<module>.py.o` bytecode files and a module archive as a C array. No prebuilt macOS binary exists upstream; `build.sh` builds it (`REGEN=1`). The host tool must be built with the same configuration header as the board; ours is `board/pika_config.h`.
- `PIKA_BYTECODE_ONLY_ENABLE` (`pika_config_valid.h`) changes one function: `pika_lines2Bytes` in `PikaParser.c` prints "can not parse python script" and returns an error. It does not remove `PikaParser.c`. The VM names `pika_lines2Bytes` in two places (`PikaVM.c`), so our build does not link `PikaParser.c` at all and `board/bc_stub.c` supplies that one function.
- `pikaVM_runByteCode(self, bytecode)` runs a bytecode array. `obj_linkLibrary` plus `obj_runModule` is the other path: it loads a module archive, and it makes one small heap object per module. The runner calls `pikaVM_runByteCode` on one array per program instead, and starts at 192 B in use (the root object, `idle=192` in every run log).

## Fit

Flash is the text column of `tiarmsize` (code plus constants). Chip flash: 65,528 B (64.0 kB). Lines: `logs/size.txt`; the prompt ladder: `logs/size-ladder.txt`. Sizes for the prompt build are from the 2026-12-06 build. An earlier build of the same sources gave 4,528 B (4.4 kB) less for three rows (the whole interface at `-Os`, the trimmed interface, exceptions off) and the same for the other two; the reason is not known, so treat those three rows as accurate to about 4.4 kB. The shipped bytecode image is 62,984 B (61.5 kB) with 5.1.1.LTS in every build. With the standalone 4.0.4.LTS it is 62,968 B (61.5 kB), 16 B smaller (`logs/size.txt`).

| Build | Change | Flash | Chip 65,528 B (64.0 kB) |
|---|---|---|---|
| Prompt | upstream's whole interface, `-Os` | 100,600 B (98.2 kB) | 35,072 B (34.3 kB) over |
| Prompt | interface cut to 21 functions and 12 classes, `-Oz` | 79,288 B (77.4 kB) | 13,760 B (13.4 kB) over |
| Prompt | exceptions off | 77,688 B (75.9 kB) | 12,160 B (11.9 kB) over |
| Prompt | own printf, strtod, strtoll (1.7 kB, `board/libc_min.c`) | 76,824 B (75.0 kB) | 11,296 B (11.0 kB) over |
| Bytecode, shipped | no parser or shell, own heap, `-Os`, 14 programs (3,305 B (3.2 kB) of bytecode) | **62,984 B (61.5 kB)** | 2,544 B (2.5 kB) spare |
| Bytecode | `-Oz` | 60,512 B (59.1 kB) | 5,016 B (4.9 kB) spare |
| Bytecode | exceptions off in the VM | 62,360 B (60.9 kB) | |
| Bytecode | list, dict and tuple literals on | 63,696 B (62.2 kB) | |
| Bytecode | the C library's malloc instead of our heap | 63,456 B (62.0 kB) | |

Where the prompt build's bytes went: `PikaParser` 17,176 B (16.8 kB), `PikaVM` 16,143 B (15.8 kB), `PikaObj` 12,902 B (12.6 kB), the generated binding 8,537 B (8.3 kB) (`logs/map-E-summary.txt`). Removing the parser is what fits it. On the bytecode build `-Oz` is 2,472 B (2.4 kB) smaller than `-Os` (60,512 B (59.1 kB) against 62,984 B (61.5 kB)). On the prompt build `-Oz` and `-Os` are within 4,528 B (4.4 kB) of each other, so no size claim is made for that pair.

**RAM is the harder limit.** The build gives the stack 1,552 B (1.5 kB) and the heap 2,048 B (2.0 kB) of the 4,096 B (4.0 kB) of RAM. The first `print` needs 1,520 B (1.5 kB) of stack (the VM runs a nested VM, painted with 0xA5 and read back; `stack=1520` in every program in `logs/run-2026-12-06-1.txt`) and 1,480 B (1.4 kB) of heap (`t_gpio`). Static data is 404 B (0.4 kB): `.data` 336 B plus `.bss` 2,116 B (2.1 kB) less the 2,048 B (2.0 kB) heap inside it, with the 1,552 B (1.5 kB) `.stack` on top, 4,004 B (3.9 kB) in all and 92 B spare (`logs/size-shipped-image.txt`, the size tool's output for the shipped image). The search for the stack and heap sizes was recorded 2026-12-05; no log was kept. What was recorded: with a 1,024 B (1.0 kB) or 1,500 B (1.5 kB) stack the board hard-faulted on the first `print`, and the fault went away when the stack was raised to 1,552 B (1.5 kB); the C library's `malloc` needed more heap than the size-aware heap in `board/heap_bm.c`; at 1,960 B (1.9 kB) of heap the class and benchmark programs exhausted the heap.

The VM stack inside the heap (`PIKA_STACK_BUFF_SIZE`) is 80 B (`board/pika_config.h`). `PIKA_ARG_NUM_MAX` is 6 (upstream 16).

## What runs

Seven programs compiled on the Mac (`board/py/t_*.py`), each run on the board and compared line by line with CPython 3 on the Mac (`host/bc_run.py`; lines starting `T:` are timings and only their label is compared). `logs/run-2026-12-06-1.txt`, `-2.txt` and `-3.txt` are three runs (each file is one run; the first run, on 2026-12-05, gave the same pass and fail results).

| Program | What it does | Heap peak | Matches CPython |
|---|---|---|---|
| `t_arith` | integers: + - * // % ** shifts, masks, comparisons | 1,508 B (1.5 kB) | yes |
| `t_str` | concatenation, length, repeat, `str(42)`, equality, `s[1]` | 1,508 B (1.5 kB) | no: `s[1]` prints nothing; the other 5 lines match |
| `t_loop` | `for` over `range`, `while`, `break`, `continue` | 1,660 B (1.6 kB) | yes |
| `t_func` | four functions, a nested call `add(sq(3), add(1, 2))` | 1,696 B (1.7 kB) | yes |
| `t_class` | a class with `__init__`, two methods, one object | 1,852 B (1.8 kB) | yes |
| `t_gpio` | `board.led(1)`, read the pad back with `board.pin(0)`, `led(0)` | 1,480 B (1.4 kB) | yes (CPython uses a stand-in `board`) |
| `t_bench` | loops and 1,000 calls, timed with `board.millis()` | 1,868 B (1.8 kB) | yes |

Pass counts: 6 of 7 in each of the three runs. In the three run logs the seven `t_*` programs show the same heap peaks, the same stack peak (1,520 B (1.5 kB)) and no byte left allocated, and their run times agree to 1 ms. The `lim_*` programs' stack peaks differ between runs (`lim_div` 696, 656 and 688 B).

What does not run (`board/py/lim_*.py`, run once per file, output in each `logs/run-2026-12-06-*.txt`):

- `lim_depth`: `d(1)` prints, `d(2)` ends with "FatalError: heap exhausted (232-byte allocation)" and the board restarts. A function that calls itself needs another 232 B block at the second level (`lim_depth` is `d(n)` returning `1 + d(n - 1)`; `t_func`, where `add(sq(3), add(1, 2))` nests calls without recursion, passes). `lim_fib` (factorial and Fibonacci) fails the same way, so there is no `fib(25)` figure.
- `lim_exc1`, `lim_exc3`: `try: x = 1 // 0 / except` stops the chip in HardFault, with or without a named exception; `lim_exc2` (`raise` in a `try`) is not caught: it prints the line after the block only. `lim_div` shows the uncaught error text "ZeroDivisionError: integer division by zero" and the program ends. Exception support is forced on in `board/pika_config.h`; upstream's default for the minimal syntax level is off. Whether the fault comes from that was not shown; cause not found.
- `lim_list`: `l = [3, 1, 2]` then `l.append(7)`: "method 'l.append' no found", because list literals are off at the minimal syntax level. With `PIKA_BUILTIN_STRUCT_ENABLE` on (`STRUCT=1`) the image links to 63,696 B (62.2 kB); a run with it on was not logged.
- These came from the first day's runs and have no saved log: string methods (`upper`, `find`, `replace`) are not in the trimmed interface, a default argument value gives a NameError, and a boolean prints as `1` where CPython prints `True`.

## Speed and start-up

Timed inside the program with `board.millis()` (1 kHz SysTick at 32 MHz); the board's counter and the Mac's clock agree to 0.05 percent over the 24 s `t_bench` run (`logs/clock.txt`). Three runs, within 1 ms of each other.

| Measure | Time | Cycles at 32 MHz |
|---|---|---|
| 10,000 passes of `while i < 10000: i += 1` | 5,738 ms | 18,362 a pass |
| 10,000 passes of `for j in range(10000): s += j` | 15,304 ms | 48,973 a pass |
| 1,000 calls of `r = add(r, j)` in a `for` loop | 3,224 ms | 103,168 a pass |
| Start of `main()` to the UART ready (`@@READY`) | 0.33 ms (10,486 counts) | |

Comparison with two other interpreters on a different chip, from their own pages in this repository (cycles a pass, so the clock does not matter; the same kind of loop but not the same loop): the Lua 5.4.9 port on the LP-MSPM33C321A at 160 MHz (`ports/lua/`) takes 79 cycles for a pass of an empty counting loop; the MicroPython port on the same board (`ports/micropython/zephyr-mspm33c321a/`) takes 803 cycles for a pass of `for i in range(10000): pass`, 453 with the flash caches on. The PikaPython passes above also do an add or a compare, so the gap is about 20 to 60 times against MicroPython, and more against Lua. The cause was not profiled.

"Start of `main()` to ready" counts SysTick from the first line of `main()` to after clock and UART setup, taken as 32 MHz; start-up code before `main()` and the time after reset until `main()` are not counted.

## What broke and what fixed it

PikaPython's source has no board layer for this chip and no example of a bytecode-only image; the project's documentation covers its prompt on larger chips. What was done: the precompiler built for the Mac, a runner, a heap that fits 4 kB, and the parser left out of the link. What broke and what fixed it:

- The prompt did not fit (11.0 kB over); the parser alone is 16.8 kB and none of the switches tried removes it. Dropping it is a link-time change, not a switch.
- The C library's `malloc` and the first heap sizes left too little for the VM's nested stack; the board hard-faulted on the first `print` (first-day runs, no saved log), and it stopped when the stack was raised to 1,552 B (1.5 kB). Fix: the size-aware heap (`board/heap_bm.c`), a larger stack, and a smaller `PIKA_STACK_BUFF_SIZE`.
- Three upstream switch settings do not compile (recorded 2026-12-05; no log was kept; checked on a clean clone of commit `99ea824`, the same commit used here, with Apple clang, `arm-none-eabi-gcc` for a Cortex-M0+ and TI Arm Clang). `PIKA_OLD_API_ENABLE 0`: 28 lines in five files still use old-API names (`PIKA_BOOL`, `PIKA_TRUE`, `__platform_printf`, `__platform_sprintf`, `__platform_memcpy`, `__platform_getchar`, `New_pikaListFrom`, `New_pikaTuple`, `pikaScriptShell`) in `PikaPlatform.h`, `PikaPlatform.c`, `PikaObj.c`, `PikaCompiler.c` and `PikaVM.c`. `PIKA_INSTRUCT_EXTENSION_ENABLE 0`: `PikaVM.c` returns `NON` where the member is `PIKA_INS(NON)`. `PIKA_PRINT_LLD_ENABLE 0`: `dataArg.c` calls `pika_platform_snprintf`, which no file in the repository declares or defines (`pika_snprintf` in `PikaObj.c` does the same job). `board/main.c` defines `pika_platform_snprintf`; the other two switches are left on.
- Only one root object may exist: a second `newRootObj` prints "root object already exists" and panics; the runner clears `__pikaMain` between programs.
- `pika_vprintf` allocates its buffer with `pika_platform_malloc`, so a heap-exhausted message may not print; the panic handler writes its own text without printf.

Verdict: the claim holds for a program that prints and calls a function once. It does not hold for recursion, exceptions or lists. How much RAM the failed programs need was not measured.

## Build and run

To rebuild you need TI Arm Clang (5.1.1.LTS gives the sizes above; `build.sh` asks `tools/frl/toolpath.py` for that version, prints a note and uses the one it finds if 5.1.1.LTS is absent, and `TC=<compiler folder>` overrides), the MSPM0 SDK 2.11.00.07, SysConfig 1.28.0 and, for the pre-compiler, a Rust toolchain (`cargo` on `PATH`, or `RUST_ENV=<file that puts cargo on PATH>`). The generated binding in `third-party/pikapython/api/` is the prompt build's; `REGEN=1` rewrites it for the bytecode build and makes the test programs' bytecode. To flash and run you also need your probe's serial number and its serial port.

```bash
cd ports/pikapython
REGEN=1 BC=1 HEAPLD=0 STACK=1552 HEAP=2048 OUT=out-bc bash build.sh   # runs the pre-compiler, builds out-bc/pika.out
cd ../..
python3 tools/preflight_image.py mspm0l1306 ports/pikapython/out-bc/pika.out
PROBE=<probe serial> mspm0l1306/tools/ocd.sh "reset halt" "program ports/pikapython/out-bc/pika.out verify" "reset run"
python3 ports/pikapython/host/bc_run.py --port <the probe's first serial port> --probe <probe serial> --runs 1 --log ports/pikapython/logs/run-mine.txt
cd ports/pikapython
bash host/size_ladder.sh      # the bytecode flash ladder; needs the REGEN=1 BC=1 build above first; writes out-size/size.txt (LOGDIR=<folder> changes it), never logs/
```

`bc_run.py` needs pyserial. `host/clock_check.py` does the clock comparison. `host/fault_dump.sh` and `host/symbolize.py` read an exception frame from the stopped chip; `host/size_table.sh` (writes to `out-size/` too) and `host/mapsum.py` are the prompt build's ladder tools (the prompt build is `BC` unset in `build.sh`).

## Changes to upstream

None to PikaPython's files. Files we added: `board/` (main, configuration header, heap, libc replacements, parser stub, trimmed `.pyi` files, stub headers, the test programs in `board/py/`, syscfg), `build.sh`, `host/`.

## If it does not work

**Hard fault on the first `print`.** The VM needs about 1,520 B (1.5 kB) of stack (logged). The fault went away when the stack was raised to 1,552 B (1.5 kB) from 1,024 B (1.0 kB) or 1,500 B (1.5 kB) (first-day run, no saved log). Build with `STACK=1552`.

**`FatalError: heap exhausted (232-byte allocation)` and the board restarts.** Cause: the 2,048 B (2.0 kB) heap is used up; a function calling itself to the second level does it. Not fixed at 4 kB in this port.

**`Error: method 'l.append' no found`.** Cause: list literals are off at the minimal syntax level, so the program's `[...]` is not built. `STRUCT=1` links the literals in (63,696 B (62.2 kB), `logs/size.txt`); a run with it on was not logged, so whether `l.append` then works is not shown.

**`Error: In bytecode-only mode, can not parse python script`.** Cause: the program was not precompiled into the image. Rerun `bash build.sh` with `REGEN=1 BC=1`.

**`Error: root object already exists`.** Cause: PikaPython allows one root object. The runner clears `__pikaMain` between programs; keep that if you change `board/main.c`.

**A default argument value gives a NameError.** Cause not found (no saved log).

**A `try` around `1 // 0` stops the chip with no output.** Cause not found. Leave `try/except` out of programs for this build.

**`build.sh` prints `cargo: command not found`.** Cause: `REGEN=1` needs a Rust toolchain. Put `cargo` on `PATH` or set `RUST_ENV=<file that does>`.

**`host/size_ladder.sh` prints sizes near 60,000 B (58.6 kB), not 62,984 B (61.5 kB).** Cause: it links whatever binding is in `third-party/pikapython/api/`, and the prompt build's binding has no test programs. Run the `REGEN=1 BC=1` build first.
