# Does Lua 5.4 run on the LP-MSPM33C321A, and how fast?

Yes. Lua 5.4.9, unmodified, gives a `>` prompt on the LP-MSPM33C321A's USB serial port at 115200 baud, with line editing, multi-line input, error tracebacks, Ctrl-C and a small `board` module for the RGB LED, a millisecond clock and the CPU cycle counter. The image is 146.5 kB of flash (14.3 percent of 1 MB) and leaves a 160 kB heap, of which 146.4 kB is free in one block right after start. `fib(25)` takes 683 ms, a 100,000-pass table-insert loop 1.17 s, and an empty loop costs 79 CPU cycles a pass. 29 of 29 prompt checks pass in each of three runs. **Status: Works**, with one limit: the LED was set and read back through the pin's input stage, not watched.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md), [its Lua questions](../../mspm33c321a/FAQ.md#lua). 1 kB = 1,024 bytes. Checked 2026-11-14 on an Intel Mac, macOS 15.7, MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, CCStudio 21.0.1 (its DSLite flasher; UniFlash 9.6.0 is also installed) and probe firmware 3.0.0.43, on one LP-MSPM33C321A with a BoosterPack stacked and left alone.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM33C321A: Arm Cortex-M33 at 160 MHz with a single-precision FPU, 1 MB flash, 256 kB RAM (`mspm33c321a/README.md`) |
| Console | UART UC12, PA10 TX and PA11 RX, reaches the probe's first serial port (`/dev/cu.usbmodem<probe serial>1` on a Mac) at 115200 baud, 8N1 (`mspm33c321a/AGENTS.md`) |
| LED used | RGB: red PC26, green PC27, blue PA2 (`mspm33c321a/blink.sh`) |
| Flash speed | 2 wait states at 160 MHz; TI's clock setup switches both flash caches on (the cache-off build in the variants table below measures what they are worth) |
| Not on the chip | No double-precision FPU: Lua's floats (64-bit doubles) run in software |

## What is here

| Part | File |
|---|---|
| Lua 5.4.9 source, every file as shipped | `third-party/lua/` (MIT, version, hash and "no changes" in its `README.md`) |
| Configuration | Compiler flags in `build.sh` and one force-included header, `board/frl_lua.h`, that sets five hooks Lua's own headers allow overriding |
| Board layer: 160 MHz clock, UART with a receive ring, SysTick milliseconds, DWT cycle counter, LEDs | `board/board.c`, `board/lua.syscfg` |
| REPL, `board` module, allocator wrapper, script runner | `board/main.c` |
| Built-in scripts (`hello`, `selftest`, `blink`, `bench`) | `scripts/*.lua`, embedded by `gen_scripts.py` |
| Build | `build.sh` |
| Prompt checks and benchmark runs from the Mac | `host/lua_host.py` (`python3 ports/lua/host/lua_host.py check --port /dev/cu.usbmodem<probe serial>1`, which resets the board first; `bench` takes the same arguments plus `--runs 3`); `host/rows.py` turns the logs into results rows |
| Raw logs and linker maps | `logs/` |

Only the base, coroutine, table, string, math and utf8 libraries are loaded, plus `board`. There is no `io`, `os`, `package` or `debug` library: the board has no file system.

## Ten-minute path

Run every command from the top of the repo clone. You need: the board and its USB cable; the MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 installed in the default macOS folders under `/Applications/ti`, and CCStudio 21.0.1 for its DSLite flasher, as listed in [`mspm33c321a/README.md`](../../mspm33c321a/README.md); and pyserial (`python3 -m pip install pyserial`). `build.sh` finds the SDK and compiler itself and looks for SysConfig in `/Applications/ti/sysconfig_1.28.0`, then `/Volumes/Seagate/ti/sysconfig_1.28.0`; if yours is elsewhere, run it as `SYSCONFIG_DIR=<SysConfig folder> ports/lua/build.sh`. Find your probe serial with `/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xdsdfu -e`, then run `mspm33c321a/tools/identify.sh <probe serial>`, which writes the connection file `mspm33c321a/MSPM33C321A_<probe serial>.ccxml` that step 2 uses.

Back the flash up before step 2 (it restores TI's demo and your own image). The backup commands, and the rule never to write the boot configuration, are in [`mspm33c321a/AGENTS.md`](../../mspm33c321a/AGENTS.md); the first one is:

```bash
/Applications/ti/ccs2101/ccs/ccs_base/DebugServer/bin/DSLite memory -c mspm33c321a/MSPM33C321A_<probe serial>.ccxml -r 0x10000000,262144 -s 32 -o main.bin
```

Steps 1 and 2 happen in a terminal on the Mac; step 3 at the prompt.

1. Build (observed on 2026-11-14 to take about 8 s; not saved).

```bash
ports/lua/build.sh                 # writes out-lua/lua.out, lua.map, size.txt
```

You should see `flash_used=150048` and `built .../lua.out`. Options: `OPT=-O2` (faster by 6 percent on fib, 60 kB larger), `CACHE=off` (switches both flash caches off after start-up, for measuring), `HEAP=<bytes>`, `STACK=<bytes>`.

2. Flash with the DSLite that comes with CCStudio 21.0.1 (about 7 s on 2026-11-14; observed, not saved). Only one program can use the probe at a time, so close any other DSLite or debugger session first.

```bash
DSLite=/Applications/ti/ccs2101/ccs/ccs_base/DebugServer/bin/DSLite
$DSLite flash -c mspm33c321a/MSPM33C321A_<probe serial>.ccxml -e -f -v out-lua/lua.out
```

The flags are DSLite's own: `-e` prints progress messages, `-f` loads the file into flash and `-v` verifies it afterwards (`DSLite flash --help`). You should see `Program verification successful`.

3. Open the console and type.

```bash
python3 -m serial.tools.miniterm /dev/cu.usbmodem<probe serial>1 115200     # pyserial; or any terminal program
```

To leave miniterm, press Ctrl-] (Ctrl-T opens its menu). Close it before running `host/lua_host.py`; two programs cannot hold the port.

```text
Lua 5.4.9  Copyright (C) 1994-2026 Lua.org, PUC-Rio
160 MHz, 11337 bytes in use, board.scripts() lists the built-in scripts
> 1 + 2
3
> function sq(n) return n * n end
> sq(12)
144
> for i = 1, 3 do
>> print(i)
>> end
1
2
3
> board.led("green", true)
> board.heap()
149880	11730	163840
```

The three numbers are the largest block `malloc` still gives out (146.4 kB), the bytes Lua holds (11.5 kB) and the heap size. The banner's `11337 bytes in use` is the same count read right after Lua started, before the prompt loop began; `board.heap()` runs later, so it reads 393 bytes more. What those 393 bytes are was not traced.

Keys: Backspace, Ctrl-U clears the line, Up and Down recall the last 8 lines, Ctrl-C stops a running line (and drops a half-typed one), Ctrl-E starts paste mode (everything up to Ctrl-D runs as one chunk with no echo, which is how the host script sends files).

### The `board` module

| Call | Does |
|---|---|
| `board.led("red" or "green" or "blue", true or false)` | Sets the LED. With one argument it returns the pin level read through the GPIO input stage. |
| `board.millis()`, `board.sleep(ms)` | Milliseconds since reset (SysTick, 1 kHz); busy wait. |
| `board.cycles()` | The 32-bit DWT cycle counter. It wraps after 26.8 s at 160 MHz. |
| `board.cpu_hz()` | 160000000. |
| `board.heap()` | Three numbers: the largest block `malloc` still gives out, the bytes Lua holds, the heap size. |
| `board.scripts()`, `board.run(name)` | List and run the scripts built into the image. They run without the Ctrl-C hook, so timings carry no hook cost. |
| `board.reset()` | System reset. |

The die temperature is not in the module (it needs an ADC channel setup that was not tried).

## What was measured

Every timing is read inside Lua with `board.cycles()`, the same DWT cycle counter the MicroPython and CoreMark runs on this board use, after two full collections, with a board reset before each of three runs. The three runs agree within 0.001 percent, so a median and the spread are the same number to the digit shown. Method and scripts: `scripts/bench.lua`, `python3 host/lua_host.py bench`. Conditions: Lua stock (64-bit integers, double floats), TI Arm Clang `-Os`, 160 MHz, both flash caches on as TI's clock setup leaves them, 160.0 kB heap.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Flash | 146.5 kB (14.3 percent of 1 MB) | `-Os`; Lua about 98 kB, C library about 22 kB, port and scripts about 11 kB | measured | `data/results/mspm33c321a.csv` row `port_flash_bytes`, variant `lua-5.4.9-ticlang-os` |
| RAM | 165.9 kB static (5.9 kB plus the 160 kB heap) and 16 kB of stack | 71 percent of 256 kB with both | measured | row `port_ram_bytes` |
| Free heap after start | 146.4 kB largest free block; Lua holds 11.5 kB | same in 3 boots | measured | row `interp_free_heap_bytes` |
| `fib(25)`, 242,785 calls | 683.3 ms, 450 cycles a call | 3 runs | measured | row `interp_fib25_ms` |
| `fib(23)` as uLisp writes it, 57,313 calls | 167.1 ms, 466 cycles a call | 3 runs | measured | row `interp_fib23_ulisp_shape_ms` |
| 100,000 passes with `table.insert` | 1,168.7 ms, 1.9k cycles a pass | table replaced every 1,000 inserts | measured | row `interp_loop_insert_100k_ms` |
| 20,000 string concatenations and a `table.concat` of 500 pieces | 4,677 ms | most of it is number to text | measured | row `interp_string_concat_ms` |
| One `tostring(i)` of an integer | 14.9k cycles (93 us) | TI's `snprintf` | measured | row `interp_tostring_cycles` |
| 100,000 passes of multiply, add, divide on doubles | 1,579.8 ms, 2.5k cycles a pass | soft double precision | measured | row `interp_float_loop_100k_ms` |
| 20,000 `math.sin` plus `math.sqrt` | 1,153.3 ms, 9.2k cycles a pass | soft double precision | measured | row `interp_float_math_20k_ms` |
| Empty loop, 200,000 passes | 79 cycles a pass | | measured | row `interp_empty_loop_cycles` |
| One full collection, small live set | 3.5 ms | about 200 small tables | measured | row `interp_gc_us` |
| Prompt checks | 29 of 29 in each of 3 runs | `python3 host/lua_host.py check` | measured | rows `port_repl_checks`, `port_stack_guard` |

Variants, same method (rows with variant `lua-5.4.9-ticlang-o2` and `-os-nocache`):

| Test | `-Os`, caches on | `-O2`, caches on | `-Os`, caches off |
|---|---|---|---|
| Flash | 146.5 kB | 206.9 kB | 146.6 kB |
| `fib(25)` | 683 ms | 640 ms | 1,052 ms |
| Table-insert loop | 1,169 ms | 1,153 ms | 1,699 ms |
| String test | 4,677 ms | 4,666 ms | 8,575 ms |
| Float loop | 1,580 ms | 1,592 ms | 3,635 ms |
| Empty loop, cycles a pass | 79 | 72 | 119 |

`-O2` buys 6 percent on call-heavy code for 60 kB of flash and nothing elsewhere. The flash caches matter more: switching both off makes the interpreter 1.45 to 2.3 times slower, because the interpreter's dispatch loop and tables are read from flash at 2 wait states.

### Against the other interpreters on this board

Different software, so this is a scale, not a head-to-head. Rows are in `data/results/mspm33c321a.csv`.

| Test | Lua 5.4.9 (this port) | uLisp 4.9a | MicroPython 1.29.0 (Zephyr) |
|---|---|---|---|
| Flash | 146.5 kB | 85.7 kB | 292.3 kB |
| RAM | 5.9 kB static, 160 kB heap, 16 kB stack | 22.6 kB static, 16 kB stack | 83.6 kB with a 48 kB heap |
| Free after start | 146.4 kB of the 160 kB heap | 2,800 of 2,800 workspace objects (21.9 kB) | 46.0 of 48 kB |
| Recursive fib, 57,313 calls (`(fib 23)`) | 167 ms | 1,700 ms | not run |
| One garbage collection | 3.5 ms (about 20 kB live) | 0.46 ms (full 21.9 kB workspace) | not run |
| Empty counting loop, cycles a pass | 79 (caches on), 119 (off) | not run | 453 (caches on), 803 (off, stock) |

Conditions that differ: uLisp ran at `-Os` with caches on (TI's clock setup, same as here); MicroPython's stock image runs with caches off and the 453 figure came from switching both on from the prompt. Lua's recursion is 10 times faster than uLisp's on the same definition and the same call count; its empty loop is 5.7 times faster than MicroPython's with caches on and 6.7 times with both off. The two collection times measure different things (a full 2,800-object workspace against about 20 kB of small tables), so they do not rank the collectors.

## Limits

- No `io`, `os`, `package` or `debug`; `require` of files is not available. Scripts are pasted (Ctrl-E, Ctrl-D) or built into the image.
- Floats are 64-bit doubles in software. The FPU does single precision only. A build with `LUA_32BITS` would use it; that needs a change to `luaconf.h`, so it was not built here (the upstream copy stays unmodified).
- Ctrl-C stops a line typed at the prompt. A pasted chunk and `board.run` scripts run without the hook, so an endless loop in them needs a reset.
- Memory limits show early. A table of 2,000 short strings needs about 94 kB (32 bytes a string, 16 bytes a table slot), so a 2,000-piece `table.concat` ran out of the 160 kB heap; the benchmark uses 500. Runaway recursion ends in `not enough memory` before Lua's own stack limit (1 million slots) is near, and the prompt keeps working, but afterwards the heap is fragmented: two full collections left a largest free block of 39.5 kB against 146.4 kB at boot, until a reset (observed 2026-11-14 and written up in the experiment page; the console output was not saved).
- The LED was set and read back through the pin's input stage. Nobody watched it, so the colors are unchecked by eye (the same limit as the status above).
- The die temperature, the BoosterPack pins, I2C, SPI and ADC are not wired into the `board` module.
- Stack depth was not measured; the 16 kB stack took every check and the memory-exhaustion tests without a fault.

## Errors met, with fixes

Each item is also a question in the [LP-MSPM33C321A FAQ, Lua group](../../mspm33c321a/FAQ.md#lua).

- **Lua build on the LP-MSPM33C321A: pressing Enter at the prompt does nothing until another key arrives, so every answer appears one line late.** `board_getc()` now drains the UART FIFO itself with the UART interrupt held off, which fixes it. The UART interrupt fires at half full (8 bytes), and the receive-timeout interrupt, enabled in `board/lua.syscfg`, did not fire for a lone byte. Not checked: whether the timeout setting reaches the UART register (it was not read back), and other timeout values. The uLisp image on this board needed the timeout interrupt for the same symptom; here it was not enough on its own.
- **Lua build on the LP-MSPM33C321A: `error: redefinition of 'time'`.** Do not define your own `time()`; the build links and runs without it. TI's `time.h` already defines `time()` as an inline call, and Lua's `math.random` seeding uses it.
- **Lua build on the LP-MSPM33C321A: `error: cannot find file "m"`.** Drop `-lm` from the link line. TI's C library has the math functions inside `libc.a`, so there is no `libm`.
- **Lua build on the LP-MSPM33C321A: `undefined symbol NVIC_SystemReset`.** Write `SCB->AIRCR` directly, as `board_reset()` in `board/board.c` does. The SDK's core header does not declare the function.
- **Lua on the LP-MSPM33C321A: `board.heap()` always reports a full heap.** Hold the probe pointer in a `volatile` variable (`board/main.c` does). The compiler removes a `malloc` and `free` pair whose block is never used, so the probe measured nothing.
- **Lua on the LP-MSPM33C321A: `not enough memory` at the prompt.** Shrink the data or build with a bigger `HEAP=<bytes>`. The default heap is 160 kB. By arithmetic (256 kB minus the static RAM and the 16 kB stack) a heap of about 230 kB fits; a larger one was not built.

## Where these facts come from

Checked 2026-11-14 on an Intel Mac with the tools listed under Terms. Numbers: `data/results/mspm33c321a.csv` (rows with variants `lua-5.4.9-ticlang-os`, `-o2` and `-os-nocache`), logs in `ports/lua/logs/`, run page `docs/experiments/2026-11-14-lua-mspm33.md`. Upstream: https://www.lua.org/ftp/lua-5.4.9.tar.gz, SHA-256 in `third-party/lua/README.md`. Board facts: `mspm33c321a/AGENTS.md` and `mspm33c321a/FAQ.md`. The comparison rows come from `ports/ulisp/README.md` and `ports/micropython/zephyr-mspm33c321a/README.md`.
