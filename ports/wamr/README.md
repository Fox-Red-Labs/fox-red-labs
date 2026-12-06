# WAMR 2.4.6 (WebAssembly) on the LP-AM243 (AM2434): two interpreters on a Cortex-R5F

Yes. WAMR 2.4.6 (the WebAssembly Micro Runtime), unmodified, runs bare metal on one Cortex-R5F core of the LP-AM243 in two builds: its classic interpreter (135.4 kB image) and its fast interpreter (142.1 kB). Both run five embedded `.wasm` modules from a prompt on the USB serial port. A host script runs 98 checks against the same `.wasm` files in the Mac's own WebAssembly engine (V8 in node): 98 of 98 pass in each of three runs per interpreter, including 17 traps (divide by zero, out-of-bounds memory, `unreachable`, stack exhaustion and others) that return WAMR's trap text with the prompt still alive, and a 6,400 kB module that fails to instantiate cleanly. **Status: Works.** `fib(20)` takes 11.9 ms in the classic interpreter and 8.6 ms in the fast one; the same function in C on this core takes 0.25 ms (47 and 34 times).

**Upstream:** WAMR, the WebAssembly Micro Runtime (Bytecode Alliance), tag `WAMR-2.4.6`, commit `0fa421193212b3fb45c7f59ec53662cc2851fcc7`, Apache-2.0 with the LLVM exception, no change to its source. **Proof logs:** `ports/wamr/logs/proof-classic-run1.txt` to `proof-classic-run3.txt` and `proof-fast-run1.txt` to `proof-fast-run3.txt`.

Terms: [vocab](../../docs/vocab.md), [LP-AM243 FAQ](../../am243x/FAQ.md). 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`python3 -m serial.tools.list_ports` lists it) and `<probe serial>` is the probe's serial number. **OCSRAM** is the chip's on-chip RAM. **DSLite** is the CCStudio command-line loader. **SysConfig** is TI's tool that generates the board set-up code. **Linear memory** is a module's own block of memory. A **trap** is WebAssembly's runtime error (divide by zero, out-of-bounds access). The **pool** is the one block of RAM WAMR allocates everything from. **AOT** is ahead-of-time compiling of a module to machine code. Checked 2026-12-05 on an Intel Mac, macOS 26.5, MCU+ SDK for AM243x 12.01.00.33, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0, CCStudio 21.0.1 (its DSLite loads the image), node 26.13 for the Mac reference, wabt 1.0.39 to turn the test modules from text into binary, one LP-AM243 with the boot switches as shipped.

## The board

| Part | Fact |
|---|---|
| Core | R5FSS0-0 Cortex-R5F at 800 MHz (`am243x/README.md`); the other cores are idle |
| Memory | 2 MB OCSRAM; the SDK's linker file gives this core 1,280 kB of it and 32 kB of TCM for `.data`; no DDR on this package |
| Console | UART0, the probe's second serial port (`<port>`), 115200 baud, 8N1 |
| Load | RAM only, with `am243x/tools/ram_run.js` (set `FRL_PROBE=<probe serial>` or `FRL_CCXML=<your .ccxml>`); flash and switches untouched; a power cycle restores the flash firmware |
| Floating point | The core has double-precision hardware (VFPv3-D16); the image is built hard-float |

## What is here

| Part | File |
|---|---|
| WAMR 2.4.6 as shipped (only the parts the build needs) | `third-party/wamr/` (Apache-2.0 with the LLVM exception; tag, commit, hashes, "no changes" in its `README.md`) |
| Build: compile flags, the SysConfig output of TI's CoreMark example (800 MHz clock, UART0), a patched linker file | `build.sh` (`INTERP=classic` or `INTERP=fast`) |
| Platform layer for bare metal (no threads, no files, no locks) | `board/platform/platform_internal.h`, `board/platform/frl_platform.c` |
| Prompt, host functions, pool | `board/main.c` |
| The same algorithms in C, for the "native" column | `board/native.c` |
| Test modules in text, binary and as C arrays | `modules/*.wat`, `modules/*.wasm`, `modules/modules.h` (made by `modules/build.js`) |
| Proof script, Mac reference, three-run driver, rows | `host/wamr_host.py`, `host/ref.js`, `host/run3.sh`, `host/rows.py` |
| Logs | `logs/` |

## Ten-minute path

Needs: CCStudio 21.0.1, the MCU+ SDK for AM243x 12.01.00.33 under `~/ti` (or `FRL_AM243_SDK=<folder>`), TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0 and `pip install pyserial`; the install steps are in [`am243x/README.md`](../../am243x/README.md). wabt and node are only for rebuilding the modules; `modules/*.wasm` are kept, so running needs neither.

1. Build (about a minute for each interpreter). Without the SDK, `build.sh` stops with `MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK`.

```bash
INTERP=classic ports/wamr/build.sh      # writes ports/wamr/out-wamr-classic/wamr.out and wamr.map (build output: do not commit)
INTERP=fast    ports/wamr/build.sh
```

Options: `OPT=-O2`, `POOL=<bytes>` (WAMR's heap, default 655,360), `WSTACK=<bytes>` (wasm stack per instance, default 32,768), `STACK=<bytes>` (C stack, default 131,072), `MINI=1` (WAMR's smaller loader; built, not run).

2. Run it (3 s; the console opens first, as in `am243x/README.md`). Set `FRL_PROBE=<probe serial>` first, or `FRL_CCXML=<your .ccxml>`.

```bash
export FRL_PROBE=<probe serial>
python3 am243x/tools/ram_capture.py ports/wamr/out-wamr-fast/wamr.out run.log --port <port> --until READY
```

Both `ram_capture.py` and the proof script `host/wamr_host.py` look for CCStudio under `/Applications/ti` and `~/ti` (`FRL_CCS` or `FRL_TI_ROOT` name another place). The proof script reads `FRL_PORT=<port>` instead of `--port`.

The first line of `run.log` is `WAMR fast READY pool=655360 wasm_stack=32768 init_us=659`.

3. Open the console in a terminal program at 115200 baud, 8N1 (for example `screen <port> 115200`; quit with Ctrl-A then K). The board is already running: press nothing to start it. It does not echo what you type; send `.echo 1` first to see it.

```text
list
MOD app 346 bytes: run fib bench
MOD algo 713 bytes: sort sieve crc32 basel gcd memory
MOD traps 199 bytes: div rem oob unreach recurse f2i icall
MOD grow 87 bytes: grow size touch
MOD bigmem 41 bytes: one
load app
OK 235 8
run fib 20
RES 6765
OK 8646
load traps
OK 217 56
run div 1 0
TRAP integer divide by zero
run div 100 7
RES 14
OK 2
```

### The prompt

One line is one command: `list`; `load <module>` (replies `OK <load_us> <instantiate_us>` or `ERR <text>`); `run <function> [integer arguments]` (replies `RES <value>` then `OK <microseconds>`, or `TRAP <text>`; host functions print lines first); `nat <function> [arguments]` (the same algorithm in C on this core); `unload`; `mem` (pool total, free and high-water mark); `ver`; `.echo 0|1`. All arguments and results are 32-bit integers. The microseconds are the board's clock from just before the call to just after it.

### The test modules

All are hand-written WebAssembly text in `modules/`. `app.wasm` is byte for byte the 346-byte module that `ports/wasm3/` runs (`fib`, an integer-mixing loop `bench`, and `run`, which says hello and blinks through four host functions; here the LED functions print `[led 1]`). The others add what that module lacks: `algo` (insertion sort of up to 16,000 numbers, a sieve of Eratosthenes, a bitwise CRC-32, a double-precision series, Euclid's gcd; 64 kB of memory), `traps` (functions that trap), `grow` (`memory.grow`) and `bigmem` (declares 100 pages, 6,400 kB).

## What was measured

Timings are the board's own microseconds, the median of 5 calls on one instance, then the median of three runs with a new image load between runs (the three runs agree within 0.5 percent). The clock is TIMER8 at a 1 kHz tick with the timer count interpolated (the SDK's `ClockP_getTimeUsec`), so a figure under about 1 ms is good to a few tens of microseconds. Conditions: `-Os`, 800 MHz, caches on as the SDK's boot code sets them, code and data in OCSRAM, software bounds checks, WAMR's pool 655,360 bytes (640.0 kB), wasm stack 32 kB.

| What | Classic | Fast | Row |
|---|---|---|---|
| Image (load size: code, read-only data, initialised data, and 4.5 kB of vectors, interrupt, cache, memory-protection and boot code) | 138,696 bytes (135.4 kB; the committed `size-classic.txt` lists six sections and sums to 134,072) | 145,560 bytes (142.1 kB) | `port_flash_bytes` |
| RAM (zero-initialised data, heap, stacks, and 5.0 kB of exception-mode stacks) | 869,416 bytes (849.0 kB) | 870,440 bytes (850.0 kB) | `port_ram_bytes` |
| of which WAMR pool, C stack | 655,360, 131,072 | same | |
| `wasm_runtime_full_init` (to the READY line) | 653 us | 659 us | `wamr_init_us` |
| Load / instantiate, `app` (346 bytes, no memory) | 95 / 6 us | 235 / 8 us | `wamr_load_us`, `wamr_instantiate_us` |
| Load / instantiate, `algo` (713 bytes, 64 kB memory) | 174 / 50 us | 534 / 53 us | same |
| `fib(20)` = 6765 | 11.88 ms | 8.65 ms | `wamr_time_us` |
| `fib(24)` = 46368 | 81.4 ms | 59.3 ms | |
| `bench(20000)`, the loop from the wasm3 port | 22.6 ms | 7.26 ms | |
| `sort(1000)`, insertion sort | 242.6 ms | 122.5 ms | |
| `sieve(60000)`, 6,057 primes | 103.1 ms | 44.4 ms | |
| `crc32(4096)` | 30.75 ms | 11.10 ms | |
| `basel(100000)`, f64 | 83.3 ms | 36.2 ms | |
| Deepest `recurse(n)` that returns (32 kB wasm stack) | 387 | 742 | `wamr_max_recursion` |
| Pool high-water mark over a whole proof run | 428,704 bytes (418.7 kB) | 427,312 bytes (417.3 kB) | `wamr_pool_highmark_bytes` |
| Proof script | 98 of 98, 3 of 3 runs | 98 of 98, 3 of 3 runs | `port_repl_checks` |

The pool high-water mark comes from growing a memory to four pages (256 kB, copied into new blocks).

### Against C on the same core, and against wasm3

The "native" time is the same algorithm in C (`board/native.c`) at the same `-Os`, run by the same prompt on the same core. Every native result equals the WebAssembly result.

| Function | Native C | Classic | Fast | Classic / native | Fast / native |
|---|---|---|---|---|---|
| `fib(20)` | 0.251 ms | 11.88 ms | 8.65 ms | 47.3 | 34.4 |
| `bench(20000)` | 0.226 ms | 22.6 ms | 7.26 ms | 100 | 32.1 |
| `sort(1000)` | 2.605 ms | 242.6 ms | 122.5 ms | 93 | 47 |
| `sieve(60000)` | 2.95 ms | 103.1 ms | 44.4 ms | 35 | 15.1 |
| `crc32(4096)` | 0.344 ms | 30.75 ms | 11.10 ms | 89 | 32 |
| `basel(100000)` | 11.0 ms | 83.3 ms | 36.2 ms | 7.6 | 3.3 |

wasm3 v0.9.0 on the LP-MSPM0G3519 (a Cortex-M0+ at 80 MHz, measured 2026-10-21, `ports/wasm3/README.md`) took 167.0 ms for `fib(20)` against 3.84 ms in C (43.5 times) and 173.9 ms for the 20,000-pass loop against 6.01 ms (28.9 times), and 1.03 ms to load the same 346-byte module. In cycles, `fib(20)` is 13.4 million for wasm3 on that chip, 9.5 million for WAMR classic and 6.9 million for WAMR fast on this one. That compares two different chips, two runtimes and two C compilers: this core clocks 10 times faster and does more per cycle, so the wall-clock gap says little about the runtimes. The slowdown against C on the same chip is the fairer figure: `fib(20)` is 47 times for WAMR classic, 34 for WAMR fast and 43.5 for wasm3 (which was not run on this core). On the integer loop the classic interpreter is 100 times slower than C against wasm3's 29; the fast interpreter is 32 (different chips and compilers). The Mac's V8 (a compiler, not an interpreter) ran `fib(24)` in 0.41 ms, one run, not saved.

The fast interpreter translates each function when the module loads: loads take 2.5 to 3.1 times longer (235 us against 95 us for the 346-byte module), the image is 6.7 kB larger, and every benchmark is 1.4 to 3.1 times faster.

## Proof

`host/wamr_host.py` loads the image (RAM only), then sends 98 checks and compares each reply with the same `.wasm` run in node by `host/ref.js`:

- 70 results: every export with a set of integer arguments (`fib`, `bench`, `run` with its printed lines, `sort`, `sieve`, `crc32`, `basel`, `gcd`, `div`, `rem`, `oob`, `recurse`, `f2i`, `icall`, `grow`, `size`, `touch`). A result is a pass when the integer is equal; for `run` the printed text must also be equal.
- 17 traps. V8 words traps differently, so the script maps each V8 message to the text WAMR must give: `integer divide by zero`, `integer overflow`, `out of bounds memory access`, `unreachable`, `wasm operand stack overflow`, `invalid conversion to integer` (NaN), `integer overflow` (out of range), `indirect call type mismatch`, `undefined element`. After every trap the next call on the same instance gives the right answer.
- Five module loads that must succeed with timings, and resource limits: `bigmem` (100 pages) must return `ERR instantiate: ... allocate linear memory failed` where the Mac instantiates it; `grow(8)` after four pages must return -1 where the Mac returns 4 (and `size` must still read 4); the prompt answers the next line.
- End check: the pool is whole afterwards: the free byte count after every module is unloaded equals the count before, and again after 30 further load and unload cycles (10 of each of `app`, `algo` and the failing `bigmem`).

The logs in `logs/proof-classic-run1..3.txt` and `logs/proof-fast-run1..3.txt` hold every line; a benchmark section follows the checks.

## Limits

- Interpreters only. WAMR's ahead-of-time mode needs its compiler (`wamrc`, built on LLVM) on the host; it was not attempted, so there is no figure for AOT code, which is where WAMR is fastest. The JIT modes are for 64-bit targets and were not considered.
- No CoreMark in WebAssembly. The Mac has no compiler that targets WebAssembly (no wasi-sdk, no clang `wasm32`), `ports/wasm3/` has no CoreMark module, and no compiler was installed for this port. The modules are hand-written text instead; the wasm3 comparison uses the one module they share.
- No WASI, no threads, no file system, no shared memory, no bulk-memory or SIMD instructions in the build. The only host libraries are WAMR's `libc-builtin` (linked, but no test module imports from it) and four host functions of ours (`putc`, `led`, `delay_ms`, `print_i32`). Floating-point arguments to host functions were not tried: the build uses WAMR's portable C native-call path (`invokeNative_general.c`), which passes integers only on this hard-float ABI.
- Memory: one 640 kB pool serves the runtime, every module, every instance and every linear memory. `memory.grow` copies into a new block while the old one is still held; a loop of `grow(1)` on a fresh instance stops with -1 at three pages (192 kB), Unknown (suspected: earlier growth steps fragment the pool), though a single `grow(2)` from two pages to four succeeds. A module that needs more fails with the error text and nothing else changes.
- `os_thread_get_stack_boundary` returns the linker's `__stack` symbol, so WAMR can see the C stack's end; recursion in the runs hit the wasm stack (32 kB) first, so the native-stack check never fired. The C stack size (128 kB) was not shrunk to find the least that works.
- The loader gets a writable RAM copy of each module (2 kB buffer, `board/main.c`) because WAMR's loader may write to the buffer; the fast interpreter's converted code lives in the pool.
- The reduced loader build (`MINI=1`) builds and was not run.
- Timer: 1 ms ticks with interpolation, as for the [SQLite port](../sqlite/README.md).
- Prompt lines are 255 characters at most; there is no flow control, so a script must read as it writes.

## The line

The MCU+ SDK 12.01.00.33 has no WebAssembly runtime (no file with `wasm` or `wamr` in its name was found under its `source/` or `examples/`), and WAMR has no bare-metal platform folder: its `core/shared/platform/` has Linux, Zephyr, RIOT, FreeRTOS-style and other ports, each with a `platform_internal.h` and a handful of `os_*` functions. The platform layer here (52 lines plus a 43-line header) was modelled on the RIOT one; the build is a shell script instead of WAMR's CMake because the SDK's linker and libraries are driven by TI's own compiler flags. Verdict: runs. The problems met are under "If it does not work".

Would upstream take it? A bare-metal platform folder for the R5F is possible, but it depends on TI's SDK headers (`ClockP`), so it would be an out-of-tree example rather than a pull request; the only upstream-relevant finding is that `invokeNative_general.c` and `BUILD_TARGET_THUMB_VFP` do not go together, which the build scripts do not warn about.

## If it does not work

**`set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>`.** Cause: the loader does not know which probe to use. Fix: set one of them, as in step 2. There is no default probe.

**`set FRL_PORT or pass --port`** (proof script) **or a serial open error** (`ram_capture.py`). Cause: no console port was named, or several probes are plugged in. Fix: set `FRL_PORT=<port>` or pass `--port <port>`, the probe's second serial port. The scripts do not guess among several probes.

**`CCStudio scripting/run.sh not found`.** Cause: CCStudio is not under `/Applications/ti` or `~/ti`. Fix: install CCStudio 21.0.1 or set `FRL_CCS` to its `ccs` folder. The scripts search only those folders and `FRL_TI_ROOT`.

**`load failed:` followed by loader output.** Cause: the image did not load; the loader's own text says why. Fix: see the console and load entries in the [LP-AM243 FAQ](../../am243x/FAQ.md). An empty console is covered there too.

**Garbage output, then a hang inside `run` (a host function got pointers as arguments, `delay_ms` waited for ever).** Cause: with `BUILD_TARGET_THUMB_VFP`, WAMR lays native-call arguments out for its assembly call stub (floating-point registers first), but the portable C stub that was linked reads them as plain integers. Fix: `-DBUILD_TARGET_THUMB`, which uses the plain integer layout. `build.sh` already sets it. It is WAMR's call stub; the flag combination is not warned about.

**`allocate linear memory failed` on every module that has memory.** Cause: with software bounds checks WAMR still gets linear memory through `os_mmap`, and a stub that returns NULL is not enough. Fix: `os_mmap` allocates from the runtime's pool, as WAMR's RIOT port does. The same text on `bigmem` is expected: its 6,400 kB cannot fit the 640 kB pool. Our first platform layer returned NULL.

**A `sort` check times out after 60 s.** Cause: a 16,000-element insertion sort takes longer than the script allows on the board. Fix: the largest `sort` check is 2,000. We set the check larger than the board can finish in time.

**Link errors about `aot/` or `compilation/` headers or `wasm_trap_delete`.** Cause: `wasm_memory.c` includes headers from those folders and `wasm_runtime_common.c` calls `wasm_trap_delete` from `wasm_c_api.c`. Fix: keep those headers and that file in the build, though no AOT or C-API code runs. It is how WAMR's sources depend on each other.

## Where these facts come from

Checked 2026-12-05 on an Intel Mac with the tools listed under Terms. Numbers: `ports/wamr/RESULTS-ROWS.csv` (made by `host/rows.py` from the logs), logs in `ports/wamr/logs/` (`proof-*-run*.txt` are the board runs; `size-classic.txt` and `size-fast.txt` list six sections, so the image and RAM figures above also count the vector, boot and exception-stack sections that `build.sh` now saves too). Upstream: https://github.com/bytecodealliance/wasm-micro-runtime tag `WAMR-2.4.6`, commit in `third-party/wamr/README.md`. wasm3 figures: `ports/wasm3/README.md`. Board facts: `am243x/README.md`, `am243x/AGENTS.md`.
