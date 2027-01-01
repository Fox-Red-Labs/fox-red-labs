# mruby/c on the LP-MSPM0L2228: a small Ruby VM in 100.2 kB of flash

> **Not in this repository:** `mspm0l2228/bench/dsflash.sh`. The steps on this page that use it will not run from a clone.

Yes. mruby/c 4.0.0 (BSD-3-Clause, `src/` unmodified) runs Ruby programs on the LP-MSPM0L2228's USB serial port: a program compiled on the Mac with `mrbc` goes into a 4 kB RAM buffer, runs as one scheduler task per file, and prints to the console. The image is 100.2 kB of flash (39.1 percent of 256 kB) and takes all 32 kB of RAM: a 21.2 kB VM pool, a 4 kB stack, a 4 kB bytecode buffer and 2.8 kB of static data. 21 of 21 test programs print, line for line, what the same VM built for the Mac prints (437 of 437 lines) and 13 of 13 board checks pass, in each of three runs. It is slow: `fib(25)` takes 17.3 s (2.27k CPU cycles a call), about twice Berry's time on this board. **Status: Works** (the display was read back through its memory registers; the glass was not watched).

Upstream: [mrubyc/mrubyc](https://github.com/mrubyc/mrubyc) release 4.0.0, commit `434bccd609f2a3e90d6bb95c458621898bc6a508` (2026-06-12), BSD-3-Clause; programs are compiled on the Mac with `mrbc` from mruby 4.0.0. Raw proof logs: `logs/`.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md). 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`ls /dev/cu.usbmodem*` lists it) and `<probe serial>` is the probe's serial number. Checked 2026-12-05 on an Intel Mac, MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite from CCStudio 21.0.1, probe firmware 3.0.0.43, `mrbc` from mruby 4.0.0, on one LP-MSPM0L2228 (Rev. A silkscreen) with nothing stacked on it.

Contents: Ten-minute path, Board classes, Configuration, Proof, Not supported, Measured, Limits, If it does not work.

## The board

| Part | Fact |
|---|---|
| Chip | MSPM0L2228: Cortex-M0+ at 32 MHz (SYSOSC), 256 kB flash, 32 kB RAM, no floating-point unit, LCD controller (`mspm0l2228/README.md`) |
| Console | UART0, PA10 TX and PA11 RX, the probe's first serial port at 115200 baud, 8N1 |
| LEDs | red PB10 (`LED.set(1, ...)`), green PB9 (`LED.set(2, ...)`) (`mspm0l2228/AGENTS.md`) |
| Display | six digit positions of the segment LCD, 4 common lines (PB24 to PB27), 24 segment lines, from TI's `lcd_write_memory` example |

## What is here

| Part | File |
|---|---|
| mruby/c, as shipped | `third-party/mrubyc/` (BSD-3-Clause, tag `release4.0.0`, commit and archive checksum in `PINNED.md`): `src/`, `mrblib/`, the licence files, the POSIX HAL and `hal/minimal.h` |
| The hardware layer upstream asks each port for: tick, console write, interrupt disable and enable, idle, abort | `board/hal.h`, `board/hal.c` |
| The `LED`, `LCD` and `Board` classes, written with mruby/c's C API | `board/board_classes.c` |
| Start-up, the built-in Ruby program in flash, the host protocol (load bytecode into RAM, run it) | `board/main.c` |
| UART, SysTick, LCD and LED layer; pins, clock, UART, LCD | `board/board.c`, `board/board.h`, `board/mrubyc.syscfg` |
| Ruby programs: built into flash, tests, speed test, probes | `ruby/builtin/`, `ruby/tests/`, `ruby/bench/`, `ruby/probes/` |
| Everything tried before it was cut down to what mruby/c runs, and the statements it does not | `ruby/wide/`, `ruby/unsupported/`, `logs/unsupported.txt` |
| Build (`mrbc` from mruby's source, the board image, the Mac reference, the size ladder) | `build.sh`, `host/ladder.sh` |
| Proof | `host/oneshot.py` and `host/console.py` (run one file, console), `host/mrubyc_host.py` (flash, tests, checks, speed, clock), `host/three_runs.sh`, `host/extra_runs.sh` (the allocator-profile and 64-bit images), `host/mac_reference.py` (the Mac side), `host/mkmrb.sh`, `host/wrap.rb`, `host/split_tests.sh`, `host/ref_main.c`; `host/rows.py` makes `RESULTS-ROWS.csv` |
| Logs | `logs/` |

## Ten-minute path

Back the flash up first, as the board's `AGENTS.md` says; this build never writes the boot configuration. Needs the MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 installed ([mac-setup](../../mac-setup/README.md)); `FRL_MSPM0_SDK`, `FRL_TICLANG` and `SYSCONFIG_DIR` point the build at other folders. When one is missing, `build.sh` prints which tool it could not find and exits with 2. `dsflash.sh` builds its connection file from `PROBE_SERIAL=<your probe serial>` (or `FRL_PROBE`) and stops with a message when neither is set; `CCXML=<file>` uses your own file instead, and `DSLITE=<path>` a DSLite other than the one in CCStudio 21.0.1. The proof scripts take a lock on the probe through `tools/frl/lock.py`, so two scripts cannot flash one board at once. The host scripts need `PROBE_SERIAL` (or `CONSOLE_PORT=<port>`) in the environment; none needs pyserial.

1. Build the compiler, the board image and the Mac reference (about 5 minutes the first time, not timed; `mrbc` is mruby's compiler, cloned from GitHub at tag 4.0.0 and built with the macOS system Ruby (2.6.10 here) and C compiler, nothing installed).

```bash
ports/mrubyc/build.sh mrbc          # mruby 4.0.0's bytecode compiler, into `ports/mrubyc/scratch` (not tracked)
ports/mrubyc/build.sh               # out-mrubyc/mrubyc.out, mrubyc.map, size.txt
ports/mrubyc/build.sh mac           # out-mrubyc/mrubyc-ref: the same VM on the POSIX HAL
```

You should see `flash_used=102616` and `built .../mrubyc.out`. Options: `OPT=-O2`, `INT64=1` (64-bit Integer), `FLOAT=1` (single-precision Float), `MATH=0`, `POOL=<bytes>`, `STACK=<bytes>`, `PROG=<bytes of bytecode buffer>`; by default the pool takes all RAM the rest leaves.

2. Flash (19 to 25 s in three runs) with TI's DSLite.

```bash
mspm0l2228/bench/dsflash.sh out-mrubyc/mrubyc.out
```

The console prints `mruby/c 4.0.0 (mruby 4.0 bytecode) on the LP-MSPM0L2228 (Cortex-M0+, 32 MHz)`, then the boot program's two lines (`boot: Ruby 4.0, mruby/c 4.0.0`, `boot: millis=26`), and the display shows `  1234`.

3. Run a Ruby file. Write it, compile it, send it:

```bash
echo 'puts "hello"; LED.set(2, true); LCD.show(42)' > hello.rb
PROBE_SERIAL=<serial> python3 ports/mrubyc/host/oneshot.py hello.rb      # compiles with mrbc, restarts the board, sends the bytecode, prints what the program printed
```

Two or more files run as concurrent tasks (`oneshot.py a.rb b.rb`). To prove it the way this page does:

```bash
OUT=out-mrubyc ports/mrubyc/host/mkmrb.sh out-mrubyc
ports/mrubyc/host/three_runs.sh out-mrubyc/mrubyc.out out-mrubyc/mrubyc-ref out-mrubyc/mrb ports/mrubyc/logs/run
```

## Board classes and the host protocol

| Call | What it does |
|---|---|
| `LED.set(n, on)` | LED n (1 red PB10, 2 green PB9). Sets the pin and returns it read back through the GPIO input stage, 0 or 1. `ArgumentError` for another n |
| `LED.pin(n)` | The same pin read back, without setting it |
| `LCD.show(number)` | A number from 0 to 999999, right-justified on the six digits, leading zeros blank; returns it. Others raise `ArgumentError` |
| `Board.millis` | Milliseconds since start (SysTick, 1 kHz) |
| `Board.pool_used` | Bytes of the VM's pool in use now |

`sleep_ms(n)`, `Mutex` and the other tasks calls are mruby/c's own. A built-in Ruby program (`ruby/builtin/boot.rb`) is compiled into flash and runs at every start; a second one (`demo.rb`: the green LED and the display count for 10 s) runs on request. Programs sent from the Mac use lines that start with byte 0x01 on the same UART (`T <n>` store n bytes of bytecode, `G` run them all, `B <k>` run built-in k, `H`, `R` restart); the format is the comment at the top of `board/main.c`. Up to four programs of 4.0 kB in all fit the buffer; each runs as one task.

## Configuration, and what it costs

mruby/c's `vm_config.h` is left as shipped; the port passes these on the compiler line (`build.sh`):

| Setting | Value | Why |
|---|---|---|
| `MRBC_REQUIRE_32BIT_ALIGNMENT` | on | the Cortex-M0+ faults on a 4-byte read at an odd address; `vm_config.h` lists this for "Cortex-M0" |
| `MRBC_USE_FLOAT` | 2 (double, in software), the default | `Float` is a double as in CRuby |
| `MRBC_USE_MATH` | 1 | the `Math` module; it costs 25.7 kB of flash (the ladder below) |
| `MRBC_INT64` | off, the default | `Integer` is 32 bits; the 64-bit build is measured below |
| `NDEBUG` | on | upstream's `MRBC_DEBUG` marks and assertions cost 31.5 kB |
| tick | `MRBC_TICK_UNIT 1`, `MRBC_TIMESLICE_TICK_COUNT 10` | SysTick every millisecond calls `mrbc_tick()`; a task runs 10 ms before the scheduler may switch |
| `MRBC_SCHEDULER_EXIT` | 1 | `mrbc_run()` returns when every task has ended, so the board can report and take the next program |
| pool | 21.2 kB, one static array | everything RAM does not need for the stack (4,096), the bytecode buffer (4,096) and static data (2,862), less 16 bytes of margin |

The size ladder, each image built and linked for this chip (`logs/ladder.txt`; only the first was run for the proof):

| Image | Flash | Note |
|---|---|---|
| default above (-Os, 32-bit Integer, double Float, Math) | 100.2 kB | the proof image |
| `MATH=0` | 74.5 kB | no `Math`, and libm's functions leave with it |
| `FLOAT=1` | 98.6 kB | single-precision Float saves 1.6 kB |
| `INT64=1` | 101.4 kB | 64-bit Integer adds 1.2 kB |
| `OPT=-O1` / `-O2` | 111.6 / 127.4 kB | |
| `NDEBUG` off | 131.7 kB | |
| `FLOAT=0` with `MATH=0` | does not build | `boxing_no.h:90:6: error: no member named 'd' in 'struct RObject'` (4.0.0 uses `.d` without the guard) |

## What changed in mruby/c

Nothing. `src/` is byte for byte the release archive's (checked against the archive). The port adds `hal.h` and `hal.c` (`hal/minimal.h` is the starting point; upstream expects one HAL folder per chip), the classes and the program loader. The release archive is used rather than the git tree because the git tree lacks the generated `src/_autogen_*.h` files, whose generator (`support/make_symbol_table.rb`) needs a newer Ruby than the 2.6.10 on this Mac (`Ripper.sexp` returns nil on `mrblib/array.rb`).

## The proof

**The Mac reference** is this VM built for the Mac (`build.sh mac`): the same `src/`, the same `MRBC_USE_FLOAT 2`, `MRBC_USE_MATH 1`, `NDEBUG` and 32-bit Integer, `-O2`, with upstream's POSIX HAL (4 ms tick, a time slice of 3 ticks), a 1 MB pool, and stubs for `LED`, `LCD` and `Board` that return what the board's do (`host/ref_main.c`). CRuby on this Mac is 2.6.10 (the system Ruby); `logs/cruby-diff.txt` lists every line where it prints something else than mruby/c, and the causes are: floats print with 6 digits in mruby/c (`0.333333`, CRuby `0.3333333333333333`), `Float#to_s` has no exponent form, exceptions print their class (`ZeroDivisionError`, CRuby `divided by 0`), `Hash#inspect`, `Integer` is 32 bits. The exact test run is mruby/c on the board against mruby/c on the Mac; CRuby is the check that the Ruby is right where it should be.

Each test program is compiled with `mrbc --remove-lv`, sent to the board's buffer, and run after a chip restart, one task per file. The host compares what the board prints with what the Mac VM prints for the same files. Lines that start with `T:` carry a time measured on the board (checked or recorded, not compared).

| Check | Result, each of 3 runs (the image was flashed fresh before each) |
|---|---|
| 21 test programs: 12 of supported features (integer, float, string, symbol, array, hash, range and block, class, exception, two tasks with `sleep_ms`, two tasks with a `Mutex`, the board classes) and 9 that print `!! L<line> <class>` for each statement mruby/c cannot run | 21 of 21 print the Mac VM's lines, 437 of 437 lines |
| 13 board checks | 13 of 13: boot program output and banner; LCD memory after `LCD.show(1234)`, `(0)`, `(50)`, `(999999)`, `(7)` decodes to `  1234`, `     0`, `    50`, `999999`, `     7`; `sleep_ms(500)` measured 501 ms (accepted 497 to 560); built-in demo runs and ends; a program that fills the pool ends in `Fatal error: Out of memory.`, the chip restarts and the next test runs; the speed test's answers equal the Mac VM's |

The two tasks print `A0 B0 A1 B1 A2 B2` (gaps of 100 ms), and two tasks adding to one counter under a `Mutex`, each holding it across `sleep_ms(3)`, end at `count=40` on both. The display was read back over the debug probe (16 words from 0x40071140, DSLite) and decoded with TI's digit table, as the Berry port does.

### Not supported by mruby/c on the LP-MSPM0L2228, and not failures

438 statements were tried; 302 run (`ruby/tests/`), and 136 raise on mruby/c (123 `NoMethodError`, 11 `Exception`, 1 `ArgumentError`, 1 `NameError`; `logs/unsupported.tsv`). The board raises the same ones: the 9 `u_` test programs print `!! L<n> NoMethodError` (or `Exception`) for them and the lines match the Mac VM's. `logs/unsupported.txt` has each statement, its error and whether CRuby runs it (it does, for all 136). What is missing, by group:

<details><summary>The statements that raise, by group</summary>

| Group | Not there |
|---|---|
| Integer, Float | `divmod`, `zero?`, `even?`, `odd?`, `fdiv`, `step`, `between?`, `succ`, `pred`, `pow`, `gcd`, `hex`; `floor`, `ceil`, `round`, `truncate`, `nan?`, `%` on a Float |
| String | `capitalize`, `reverse`, `succ`, `eql?`, `equal?`, `sub`, `gsub`, `%` formatting, `concat`, `chars`, `each_char`, `lines`, `freeze`, `swapcase`, `count`, `delete`, `squeeze`, `center` |
| Array | `sum`, `inject`/`reduce`, `*`, `flatten`, `zip`, `each_slice`, `each_cons`, `take`, `drop`, `sort_by`, `compact`, `delete`, `insert`, `find`, `partition`, `min_by`, `to_h`, `rotate`, `sample`, `reverse_each` |
| Hash | `key?`, `each_pair`, `select`, `reject`, `to_a`, `min_by`, `sum`, `any?`, `sort_by`, `invert`, `find`, `values_at`, `store`, `transform_values`, `each_with_object` |
| Range | `to_a`, `include?`, `cover?`, `sum`, `map`, `select`, `inject`, `min`, `max`, `size`, `step` (only `each`, `first` and `last` ran); String ranges raise `ArgumentError` |
| Procs | `->` lambdas and `proc` do not run (opcode `0x61` is unimplemented; the console line was seen but not saved), so closures, `&:symbol`, `&blk` to `map` fail |
| Classes | class variables (`@@x`: opcode `0x1c` unimplemented, seen but not saved), `respond_to?`, `send`, `frozen?`, `instance_of?`, `superclass`, `.class.name`, `"#{self.class}"` prints empty; `puts obj` prints an address, not `to_s` |
| Exceptions | `Integer("x")`, `Array#fetch`, `Hash#fetch` with a missing key |

</details>

mruby/c's README says it targets "small size rather than execution speed"; the table agrees on the first half.

Two programs make the VM crash, on the Mac build and on upstream's own `sample_scheduler` built with its default config (both exit with signal 11, `logs/mac-probes.txt`): `def o.single` on an object (a singleton method, `ruby/probes/p01_singleton_method.rb`), and `[obj].inspect` where `obj` defines its own `inspect` (`p02_user_inspect_in_array.rb`). They are left out of the tests; neither was run on the board (a crash there stops in the hard-fault handler until the probe resets it).

### A check without addresses

The exception test prints `e.message`, not `e.to_s` or `e.inspect`: mruby/c prints an object's address (`#<RuntimeError:202009f0>`), and addresses differ between two builds.

## What was measured

Timings come from `Board.millis` (SysTick, 1 kHz) inside the program; flash and RAM from the linker map (`logs/size.txt`). The pool numbers come from the allocator's statistics and from painting the pool at start.

| What | Number | Conditions | Level |
|---|---|---|---|
| Flash | 100.2 kB (39.1 percent of 256 kB) | `-Os`; code 86.8 kB, read-only data 12.8 kB; mruby/c's objects 61.5 kB (`vm` 13.8, `c_string` 6.7, `c_array` 6.4, the built-in library bytecode 4.2), the TI C library and compiler runtime 12.6 kB (`printf` 4.2 kB, soft-double maths), the port 3.1 kB; the rest the map does not attribute to a name | measured (map file) |
| RAM | 32.0 kB of 32 kB: 21.2 kB pool, 4.0 kB stack, 4.0 kB bytecode buffer, 2.8 kB static | the three buffers are fixed arrays | measured (map file) |
| Pool free after start | 16.3 kB free of 21.2 kB after the boot program ended (4.9 kB in use); the allocator reports a total, not a largest block | same in 3 boots | measured |
| Pool touched by a program | 6.0 kB for most tests (a fresh VM with the built-in library and one small task); 8.0 kB for the class test, 7.8 kB for the two-task tests, 6.2 kB for the speed test | the pool is painted at reset and counted after each run: the bytes that differ, so an upper bound of the peak | measured |
| Pool peak (allocator profile, 12 of 12 checks, 21 of 21 programs) | 5.2 kB (most programs) to 7.7 kB (the class test); the two-task tests 6.9 and 7.1 kB | the same tests on the image built with `MRBC_USE_ALLOC_PROF` (not the proof image; no speed test run on it) | measured |
| C stack | 4.0 kB; 2.9 kB never used in most tests, 2.5 kB after the float test (printing floats) | paint and scan | measured |
| Start-up | first byte 12 ms after SysTick starts (12 to 21 ms from the restart command on the host); boot program's output done at 26 ms; ready 43 to 297 ms after the restart command | 3 boots | measured |
| `fib(20)`, 21,891 calls | 1,613 ms (2.36k cycles a call) | 3 runs | measured |
| `fib(23)`, 92,735 calls | 6,679 ms (2.31k cycles a call) | 3 runs | measured |
| `fib(25)`, 242,785 calls | 17,255 ms (2.27k cycles a call) | 3 runs | measured |
| 100,000 passes of `(0..99999).each { \|i\| acc += i }` | 9,181 ms | 3 runs; the sum wraps at 32 bits (704,982,704 on the Mac VM too) | measured |
| 100,000 passes of `(0..99999).each { \|i\| }` | 7,912 ms (2.53k cycles a pass) | 3 runs | measured |
| 100,000 passes of `while i < 100000; acc += i; i += 1; end` | 2,713 ms | 3 runs | measured |
| 100,000 passes of `while i < 100000; i += 1; end` | 1,708 ms (547 cycles a pass) | 3 runs | measured |
| 64-bit Integer image, `fib(25)` | 17,555 ms (about 2 percent slower); all 21 programs and 13 checks pass on it too | 1 run | measured |
| Board clock against the Mac | the board counter runs 0.93 percent fast: 1,009.3 board ms per Mac second over 329.6 s (333 samples, line fit, residual 14.3 ms rms); every ms figure here is board time. It is a row in `RESULTS-ROWS.csv` | | measured |

### mruby/c on the LP-MSPM0L2228 beside the interpreters already measured in this repository

Different software on different chips: a scale, not a head-to-head. Berry is on this same board, built the same way. The Lua and uLisp figures come from the LP-MSPM33C321A (Cortex-M33, 160 MHz, flash caches on); JerryScript's from the same board and from the LP-MSPM0G3519 (Cortex-M0+, 80 MHz).

| | mruby/c 4.0.0 | Berry 1.1.0 | Lua 5.4.9 | JerryScript 3.0.0 | uLisp 4.9a |
|---|---|---|---|---|---|
| Chip, clock | MSPM0L2228, M0+, 32 MHz | MSPM0L2228, M0+, 32 MHz | MSPM33C321A, M33, 160 MHz | MSPM0G3519, M0+, 80 MHz | MSPM33C321A, M33, 160 MHz |
| Flash | 100.2 kB | 126.3 kB | 146.5 kB | 298.8 kB | 85.7 kB |
| RAM | 32 kB in all (pool 21.2 kB) | 32 kB in all (heap 26.0 kB) | 160 kB heap | 128 kB (heap 72 kB) | 22.6 kB static, 16 kB stack |
| `fib(25)` | 17,255 ms | 8,292 ms | 683 ms | 9,149 ms | not run |
| Cycles a call | 2,274 | 1,093 | 450 | 3,000 | not run |
| Empty loop, cycles a pass | 2,532 (a block call a pass); 547 (`while`) | 591 (a range loop) | 79 | 880 | not run |

Sources: `ports/berry/README.md`, `ports/lua/README.md`, `ports/jerryscript/README.md`. mruby/c's own README gives one memory figure, "memory size (RAM) < 40KB" against "< 400KB" for mruby, and the aim "small size rather than execution speed"; it publishes no speed or flash number for any chip. This port's total RAM, 32 kB with a 21.2 kB pool, fits that. A conference talk (RubyConf 2019, "mruby/c: running on less than 64KB RAM microcontroller") says the VM runs on 64 kB and "32 kB accordingly" and uses about 1/5 of mruby's RAM; it gives no benchmark. The 32-bit Integer makes mruby/c smaller than Berry (a 21 percent smaller image) and its method calls cost about twice Berry's cycles.

## Check it by eye

Look at the six digits of the LCD while `boot.rb` runs: they show `  1234`. Nothing to wire.

## What it took

The expectations written before the first run (`EXPECTATION.txt`) held for flash (about 100 kB), RAM and pool use (3 to 9 kB for most programs), and the test results. They missed on four numbers: `fib(25)` was expected at 4 to 7 s (500 to 900 cycles a call) and took 17.3 s (2.27k cycles a call); an empty counted loop was expected at 150 to 300 cycles a pass and costs 547 (`while`) or 2,532 (a block call); the first output was expected within 5 ms of SysTick start and came at 12 ms; and the board clock was expected within 0.1 percent of the Mac and runs 0.93 percent fast. The speed guess came from desktop figures that do not carry over to a 32 MHz core without a hardware divider or fast flash.

mruby/c ships a desktop sample and a HAL template; no mruby/c example was found in the MSPM0 SDK 2.11.00.07 for this board, and TI's LCD example only cycles characters. What existed: `hal/minimal.h` and the sample programs (`sample_c/`), the build for POSIX, TI's LCD example and DriverLib. What was done: a HAL, three classes, a built-in program, a bytecode loader over the serial port, one SysConfig file (TI's LCD example plus UART0 and two pins), and a test host. Problems met and their fixes:

| Problem | Fix |
|---|---|
| The release's generated tables (`src/_autogen_*.h`) are not in the git tree and cannot be made with the macOS system Ruby (2.6.10) | take the release archive |
| `Math::PI` and `Math::E` were `NameError` on the board only | the host sent a second program in the same boot, and the port called `mrbc_init()` again without `mrbc_cleanup()`: the symbol table kept pointers into the old pool. `mrbc_cleanup()` before each later `mrbc_init()`. |
| The host hung in `Console.drain` and wrote past the serial buffer (EAGAIN) | host fixes: drain clears its buffer, write waits for room |
| A program load that stopped half way left the board waiting for bytes | the host sends padding bytes and a restart if the board does not answer in 3 s |
| The link failed by 5 bytes when `mrbc_cleanup` was added | the pool sizing takes 16 bytes of margin |
| 4,096-byte buffer too small for the wrapped test programs (6.4 kB) | tests run as written; only the `u_` programs are wrapped (largest 3.5 kB) |
| `puts` of an object, and `e.inspect`, print addresses | removed from the tests (see "A check without addresses") |
| Singleton methods and a user-defined `inspect` inside an array crash the VM (also in upstream's own sample) | left out, recorded under the proof |

Verdict: it runs from flash with a scheduler, `Mutex`, `sleep_ms`, strings, arrays, hashes, classes and exceptions, a new program needs no reflash, and 21 of 21 test programs match the Mac VM line for line. What the chip costs is time (a method call is 2.27k to 2.36k cycles, so a Ruby program that calls methods in a loop runs at tens of thousands of calls a second at best) and the subset: 136 of 438 statements tried are not there.

## Limits

Bytecode only: Ruby source must be compiled on the Mac with `mrbc` (mruby 4.0.x; the loader checks for RITE format `0400`). Four programs and 4.0 kB of bytecode at a time. A fatal error (out of memory, a crash in the VM) restarts or stops the chip, not a Ruby exception. 32-bit Integer by default. No file system, no `Time`, no `require`. Output from a program goes out at 115200 baud and blocks while it does.

## If it does not work

**`Fatal error: Out of memory.` and the board restarts.** Cause: the program needs more than the VM's memory pool. A smaller program, or a different `POOL=` at build time, fixes it.

**`FLOAT=0` with `MATH=0` fails with `boxing_no.h:90:6: error: no member named 'd' in 'struct RObject'`.** Cause: mruby/c 4.0.0 uses `.d` without the guard. Build with the default `FLOAT` setting.

**`NameError` for `Math::PI` and `Math::E` on the board only.** Cause: a second program in the same boot called `mrbc_init()` without `mrbc_cleanup()`, so the symbol table kept pointers into the old pool. The host restarts the board before each program and the port calls `mrbc_cleanup()`.

**`NoMethodError` or `Exception` on a lambda, `@@x`, `send` and the like.** Cause: not in mruby/c 4.0.0; the table above lists what is missing.

**The VM crashes (hard fault) on a singleton method or on `[obj].inspect` with your own `inspect`.** Cause: upstream bug, also in its own `sample_scheduler` on the Mac. Avoid both.

**`mrbc not found: run ports/mrubyc/build.sh mrbc`.** Cause: step 1's first command was skipped. Run it.

**`SYSCONFIG FAILED`, `MRBC BUILD FAILED` or `BUILD FAILED` from `build.sh`.** The script prints the last lines of the failing log (`sysconfig.log`, `mruby-build.log`, `build.log`).

**A script exits with `set PROBE_SERIAL ...`, or the console port does not open.** Set `PROBE_SERIAL=<serial>` or `CONSOLE_PORT=<port>`.

