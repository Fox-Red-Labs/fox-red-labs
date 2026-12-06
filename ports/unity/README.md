# Unity unit tests on the LP-MSPM0C1104: a test framework in 16 kB of flash and 1 kB of RAM

> Disclosure: Fox Red Labs is a lab run by a TI employee on personal time. Not affiliated with, sponsored by, or endorsed by Texas Instruments or any other manufacturer.

**Short answer.** Unity v2.7.0 (ThrowTheSwitch, MIT), with no change to its source, runs its tests on the smallest MSPM0 LaunchPad development kit. The framework is 915 bytes of flash and 136 bytes of RAM. A 91-test suite that uses every assertion family Unity keeps without floating point fits at 15,320 of 16,384 bytes (16 kB), prints the same 97 lines as the Mac, and uses at most 405 bytes of the 1,024 bytes (1 kB) of RAM (static data plus the deepest stack). A second suite of 12 tests checks the chip itself (GPIO, timers, the two oscillators, flash, CRC, stack) with no wire or button. Floating-point assertions are the part that does not fit.

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. `<port>` is the probe's serial device (`venv/bin/python3 -m serial.tools.list_ports` lists it, once the venv below exists) and `<serial>` is the probe's serial number. **Rung**: one row of the size ladder, a set of Unity configuration options. **Host checks**: what the host script verifies about Unity's report (see "Two kinds of count"). **Proof suite**: our test file that exercises every assertion family. **setjmp**: the C call Unity uses to leave a failed test early. **CMock**: a mocking tool from the same project; Unity's "details" option is for it. **DriverLib**: TI's C library for the chip's peripherals. **TIMG8**: a 16-bit timer used as the cycle counter. **`-Os`, `-O2`, `-Oz`**: compiler settings for small code, fast code and smallest code. **Painted stack**: the stack is filled with a pattern at start, so the untouched part shows how deep it went.

## What is here

| Path | What |
|---|---|
| `build.sh` | Builds one suite for the chip with one rung of the ladder (`OUT=<scratch> SUITE=suite_assert RUNG=lean bash build.sh`). Build only; touches no board |
| `build_mac.sh` | Builds the same suite, runner and Unity for the Mac, for the line-for-line comparison |
| `rungs.sh` | The ladder's rungs: the Unity options of each |
| `board/` | `board.c` (UART output, TIMG8 cycle counter, stack paint, start and end of a run), `unity_config.h`, `c1104.syscfg` |
| `tests/` | `suite_assert.c` (proof suite), `suite_hw.c` (hardware suite), `suite_bench.c` (assertion timing), `min.c` (one test, for the framework alone) |
| `host/` | `run_suite.py` (drives the board, compares with the Mac), `gen_runner.py` (test runner), `selftest.py` (upstream's own tests in pieces), `ladder.sh`, `cost.sh`, `map_sizes.py` |
| `logs/` | `size.txt` (ladder and per-test cost), `*-summary.txt` and `*-run<n>-board.txt` (three runs of each suite), `selftest-*` |
| `../../third-party/unity/` | Unity v2.7.0: `src/`, `LICENSE.txt`, the configuration guide, `auto/` (test runner generator, Ruby), `test/tests/` (upstream's self-test files) |

Upstream: ThrowTheSwitch/Unity tag v2.7.0, commit b6763fbd9cedfacaa89e2ad9fd00d615a234e355, MIT licence (`third-party/unity/LICENSE.txt`, copyright 2007-26 Mike Karlesky, Mark VanderVoord and Greg Williams). Of the repository only `src/`, the licence, the configuration guide, `auto/generate_test_runner.rb` with the two files it loads, and `test/tests/` are kept.

## The board

LP-MSPM0C1104: Cortex-M0+ at 24 MHz, 16 kB of flash, 1 kB of RAM, no SysTick (see [`mspm0c1104/FAQ.md`](../../mspm0c1104/FAQ.md)). UART0 on PA27 (TX) and PA26 (RX) goes to the probe's serial port. The red LED is PA22.

## Run it

```bash
OUT=<scratch folder> SUITE=suite_assert RUNG=lean bash ports/unity/build.sh                 # chip image
OUT=<scratch folder> SUITE=suite_assert RUNG=lean bash ports/unity/build_mac.sh             # the Mac build
python3 tools/preflight_image.py mspm0c1104 <scratch>/suite_assert-lean/unity.out
python3 tools/frl/frl.py backup --board mspm0c1104 --probe <serial>                         # keep the original image
python3 tools/frl/frl.py flash --board mspm0c1104 --image <scratch>/suite_assert-lean/unity.out --probe <serial>
python3 tools/frl/frl.py verify-image --board mspm0c1104 --image <scratch>/suite_assert-lean/unity.out --probe <serial>   # read-back check
python3 -m venv venv && venv/bin/pip install pyserial                                      # once
venv/bin/python3 ports/unity/host/run_suite.py --port <port> \
  --mac <scratch>/suite_assert-lean-mac/unity_mac --log-dir <scratch>/logs --tag assert --runs 3 --prefix-check
```

The image waits for the byte `g` on the serial port, runs the whole suite, prints Unity's output, then lines that start `#FRL` (cycle counts and stack use), and resets the chip so the next run starts the same way. Point `--log-dir` away from `ports/unity/logs`, which holds the shipped proof logs. The hardware suite is built with `SUITE=suite_hw` (no Mac build) and run with `venv/bin/python3 ports/unity/host/run_suite.py --port <port> --log-dir <scratch>/logs --tag hw --runs 3 --expect-all-pass`.

## Fit: the size ladder (`logs/size.txt`)

Flash and static RAM in bytes, TI Arm Clang 5.1.1.LTS, `-Os`. "min" is the framework with one test and one assertion. "wide" is the 91-test proof suite. Every row changes one Unity option from its defaults, except the two lean rows.

| Rung | What it does | min flash / RAM | wide flash / RAM | Cost to the user |
|---|---|---|---|---|
| default | float on, double off, 64-bit off (32-bit chip), setjmp on | 3,128 / 156 | 18,240 / 165 (**1,856 over**) | none; does not fit with the wide suite |
| `UNITY_EXCLUDE_FLOAT_PRINT` | float asserts keep, failures print no numbers | 3,128 / 156 | 16,192 / 165 | float failures say only "Values Not Within Delta" |
| `UNITY_EXCLUDE_FLOAT` | no float, no double | 3,128 / 156 | 15,368 / 165 | no float assertions |
| `UNITY_INCLUDE_DOUBLE` | adds double | 3,128 / 156 | 20,200 / 169 | (an addition, not a saving) |
| `UNITY_SUPPORT_64` | adds INT64, UINT64, HEX64 | 3,680 / 180 | 21,104 / 193 | (an addition) |
| `UNITY_EXCLUDE_SETJMP_H` | no setjmp | 3,040 / 52 | 17,888 / 61 | a failed assertion does not leave the test; helpers cannot assert |
| `UNITY_EXCLUDE_DETAILS` | drops CMock's detail scratch fields | 3,048 / 148 | 18,192 / 157 | CMock-style detail messages |
| `UNITY_INCLUDE_PRINT_FORMATTED` | adds TEST_PRINTF | 3,352 / 156 | 19,720 / 165 | (an addition) |
| `UNITY_INCLUDE_EXEC_TIME` | per-test time | 3,248 / 164 | 18,360 / 173 | (an addition) |
| **lean**: no float plus no details | **the shipped rung** | **3,048 / 148** | **15,320 / 157** | no float; no CMock details |
| lean plus no setjmp | | 2,944 / 44 | 15,184 / 53 | as no-setjmp |
| lean at `-O2` | | 6,256 / 148 | 20,088 / 157 (over) | the framework doubles in size; cause unknown |
| lean at `-Oz` | | 3,096 / 148 | 14,968 / 160 | |

**Shipped rung: lean at `-Os`.** Float is the only option that decides fit: software floating point plus the float printing code add 2,872 bytes (2.8 kB) to the proof suite, and the printing alone is 2,048 of them. Setjmp is kept because Unity's fail, ignore and pass forms leave a test through it; dropping it would save 136 bytes of flash and 104 bytes of RAM and make the failing tests of the proof suite behave differently. The details option saves only 48 bytes, but nothing on the chip uses it. 64-bit support is off by default on this core and stays off. `-Oz` would save another 352 bytes; it was not used so that the numbers here match the usual `-Os` of the other ports.

Two things in Unity v2.7.0's source, found while building the ladder: the configuration guide names the option `UNITY_EXCLUDE_SETJMP`, but the code tests `UNITY_EXCLUDE_SETJMP_H`; and with `UNITY_EXCLUDE_FLOAT_PRINT` the functions behind `TEST_ASSERT_GREATER_THAN_FLOAT` and its greater/less relatives and behind `TEST_ASSERT_FLOAT_NOT_WITHIN` are compiled out while the macros stay (`TEST_ASSERT_FLOAT_WITHIN` is unaffected), so a test using them fails to link with `unresolved symbol UnityAssertGreaterOrLessFloat`. Unity's main branch was not re-checked. The proof suite leaves that one assertion out on that rung.

Upstream's runner generator (`auto/generate_test_runner.rb`) puts one 12-byte entry per test in an array on `main`'s stack. In 1 kB of RAM that is 12 bytes of stack per test; the 91-test proof suite would take 1,092 bytes (1.1 kB), more than all the RAM. `host/gen_runner.py` writes the same runner with a `static const` table in flash and calls Unity's own `UnityDefaultTestRun`, which is what `RUN_TEST` calls. It finds tests the way the generator does; on the 42-test strings self-test file its test names and line numbers equal the generator's.

## Proof suite 1: `tests/suite_assert.c`

91 tests: 22 meant to pass, 66 meant to fail, 3 meant to be ignored (the names start `test_PASS_`, `test_FAIL_`, `test_IGN_`). They cover booleans; integers of each width (INT, INT8, INT16, INT32, UINT, UINT8, UINT16, UINT32, CHAR, shorthand EQUAL); NOT_EQUAL; hex of each width; bits and single bits; WITHIN of each family; greater and less than (and or equal); strings (equal, length, not equal, null, newlines); memory and memory arrays; arrays of integers, hex, characters and strings, array WITHIN, EACH_EQUAL, EMPTY; pointers (equal, null, arrays); and the fail, ignore, pass and message forms. Families the configuration removes (float, double, 64-bit, formatted print) are guarded by Unity's own macros in the suite. The same source, runner and unchanged `unity.c` are built for the Mac with the chip's 32-bit integer and pointer widths forced (`board/unity_config.h`), so values and pointer digits print alike.

`host/run_suite.py` checks, for each of three runs: every test's lines (file, line number, name, result, message, including the values in each failure) equal the Mac's; the set of tests is the same; the summary, rule and verdict lines are equal; the counts "Tests, Failures, Ignored" are equal; the whole output is equal line for line; each test's result matches its name; the board finished and reset itself. That is 188 checks a run.

| Run | Host checks | Unity's own count | Board time |
|---|---|---|---|
| 1 | 188 of 188 | 91 Tests, 66 Failures, 3 Ignored | 0.14 s |
| 2 | 188 of 188 | 91 Tests, 66 Failures, 3 Ignored | 0.18 s |
| 3 | 188 of 188 | 91 Tests, 66 Failures, 3 Ignored | 0.14 s |

**Two kinds of count.** "Host checks 564 of 564" says Unity reported what it should: every line equals the Mac's and every test did what its name says. "66 Failures" is Unity's own count and is the number of tests written to fail; it is not an error. A run with a wrong report would show fewer host checks, not fewer failures.

Image: 15,320 bytes (15 kB) of flash (text 15,320, data 0), 157 bytes of static RAM, a 864-byte stack of which at most 248 bytes were used (the stack is painted with a pattern at start; three runs gave 232, 232 and 248 bytes). The image reads back equal after flashing (`frl verify-image`).

## Proof suite 2: `tests/suite_hw.c`, the chip tests itself

12 tests, no wire or button. They pass 3 of 3 runs (45 of 45 host checks; Unity: 12 Tests, 0 Failures, 0 Ignored). The numbers behind them are in `logs/hw-run<n>-board.txt`.

| Test | What it checks | Measured (3 runs) |
|---|---|---|
| GPIO | PA22 follows the data register 16 times, and a toggle flips it | pass |
| timer counts | a `delay_cycles(30000)` reads 30,000 plus or minus 150 on the cycle counter | 30,044 to 30,084 |
| timer across wraps | 20,000 reads of the 32-bit cycle count never go backwards across the 16-bit wraps of TIMG8 (more than four wraps) | pass, span about 820.5k cycles |
| timer interrupt | TIMA0 interrupts every millisecond: ten ticks within 2k cycles of 240,000 | 239,990 to 239,992 |
| oscillators, counter | frequency clock counter, SYSOSC cycles over 32 LFCLK periods, nominal 23,437.5, limit plus or minus 1,290 (5.5 percent) | 23,437 to 23,442 |
| oscillators, timer | SYSOSC cycles between 1,000 edges of TIMG14 clocked from LFCLK, nominal 732,421, limit 5.5 percent plus one LFCLK tick | 732,467 to 732,577 |
| flash table | a 256-byte table in flash against its known CRC-32 (0x29058C73) | pass |
| hardware CRC-16, standard | the CRC peripheral on the string `123456789` gives 0x29B1 | pass |
| hardware CRC-16, flash | the CRC peripheral against a software CRC-16 over the first 2 kB of flash (0xD7F3) | pass |
| chip identity | factory region reports 16 kB of main flash and 1 kB of SRAM (part number field 0xBBA1) | pass |
| RAM | walking ones through a 16-word buffer | pass |
| stack | after the other tests, the stack has not used all but its last 128 bytes | peak 148 to 184 of 872 bytes |

The oscillator limit is the sum of the two data-sheet tolerances: SYSOSC plus or minus 2.5 percent and LFOSC plus or minus 3 percent (data sheet SLASF90E sections 7.9.1 and 7.9.2). Both measures sit within 0.03 percent of nominal, so the two oscillators are off together on this board. The [Embassy port](../embassy-mspm0/README.md) timed the 32 kHz oscillator against the Mac and found it 0.58 percent fast.

## Upstream's own self-test

Unity's own tests (`test/tests/test_unity_*.c`) are built unchanged, with `UNITY_OUTPUT_CHAR` set to their `putcharSpy` as their own makefile does, the lean rung, and the runner from `host/gen_runner.py`. No whole file fits as one image except strings and memory, so `host/selftest.py` builds each file in pieces of tests that fit 16 kB (the pieces are chosen from the size of the whole file), flashes each piece, runs it three times, and compares it with the Mac running the same piece. Counts add up over the pieces (Tests, Failures, Ignored):

| Upstream file | Tests | Pieces | Chip, 3 runs | Mac, whole file | Host checks |
|---|---|---|---|---|---|
| `test_unity_strings.c` | 42 | 2 (whole file is 13.8 kB) | 42, 0, 0 | 42, 0, 0 | 162 of 162 |
| `test_unity_memory.c` | 14 | 1 | 14, 0, 0 | 14, 0, 0 | 60 of 60 |
| `test_unity_core.c` | 26 | 1 | 26, 2, 4 | 26, 2, 4 | 96 of 96 |
| `test_unity_integers.c` | 258 | 7 (40 tests each, 8.3 to 11.9 kB) | 258, 0, 0 | 258, 0, 0 | 900 of 900 |

So 340 upstream tests (strings, memory, core, integers) ran on the chip with output equal to the Mac's; 2 of the 26 core tests fail the same way on both (below). The whole `integers` file (258 tests, 52,976 bytes (51.7 kB) in one piece, over three times the flash) ran in 7 pieces. Not run on the chip: `test_unity_arrays.c` (274 tests; Mac only: 274, 3 failures, 44 ignored; the chip's result is not known), the float and double files (they need the float rungs; not attempted), the 64-bit file (`UNITY_SUPPORT_64` adds 552 bytes of framework), and the parameterized files (they need the upstream generator's parameter support, which the flash-table runner does not have).

The 2 failures and 4 ignored in `core` are the same on the chip and on the Mac. The four ignored tests are the "details" tests, ignored because the lean rung excludes details. The failing one, `testFailureCountIncrementsAndIsReturnedAtEnd`, fails the same way on both; the cause was not traced (the file is written for upstream's own generated runner, which this port replaces). Mac pointer width does differ from the chip in the arrays file (three pointer-array tests fail on the Mac with the forced 32-bit widths), which is one reason that file was not used as a chip-against-Mac check without a look at each line. Transcripts: `logs/selftest-<file>-run1-board.txt` (run 1 of every piece) and `logs/selftest-summary.txt`.

## Numbers

Flash and RAM come from the linker map and `tiarmsize`; RAM is static data plus the deepest stack. Times are CPU cycles of the on-chip counter; 24 MHz nominal. The oscillator was not timed against an outside clock here; the Embassy port found this board's 32 kHz oscillator 0.58 percent fast, so milliseconds here may be that far off a stopwatch.

| What | Flash | Static RAM | Stack peak | Total RAM |
|---|---|---|---|---|
| Unity alone (`unity.c`) | 915 | 136 (the `Unity` structure with its jump buffer) | | |
| Board layer (UART, timer, start, end) | 1,723 | 12 | | |
| Framework, board layer and one test, image | 3,048 | 148 | 0 measured | |
| Proof suite 1 (91 tests), image | 15,320 | 157 | 248 of 864 | 405 of 1,024 |
| Hardware suite (12 tests), image | 6,600 | 152 | 184 of 872 | 336 |
| Timing suite (10 tests), image | 6,096 | 274 | 152 of 744 | 426 |

| Cost | Value | Method |
|---|---|---|
| Flash per test | 58 bytes | N tests of one assertion each, 1 to 40, linear fit (3,256 to 5.4 kB) |
| Flash per `TEST_ASSERT_EQUAL_INT` | 14 bytes | one test with 1 to 40 of them (3,256 to 3.7 kB) |
| Flash per `TEST_ASSERT_EQUAL_STRING` | 12 bytes | the same (3,296 to 3.7 kB) |
| Flash per `TEST_ASSERT_TRUE` | 16 bytes | the same (3,056 to 3.6 kB) |
| Flash per test of the real proof suite | 135 bytes | first 1, 20, 40, 60, 91 tests: 3,120 to 15 kB (many assertions per test) |

| Passing assertion | Cycles | Microseconds at 24 MHz |
|---|---|---|
| `TEST_ASSERT_EQUAL_INT`, `_UINT8`, `_HEX32` | 33, 34, 33 | 1.4 |
| `TEST_ASSERT_BITS` | 36 | 1.5 |
| `TEST_ASSERT_INT_WITHIN` | 46 | 1.9 |
| `TEST_ASSERT_EQUAL_STRING`, 8 characters | 152 | 6.3 |
| `TEST_ASSERT_EQUAL_MEMORY`, 16 bytes | 268 | 11.2 |
| `TEST_ASSERT_EQUAL_INT_ARRAY`, 8 elements | 301 | 12.5 |
| `TEST_ASSERT_TRUE` | under 7 (the macro is an inline compare; the loop itself costs 9) | |

Each figure is 2,000 passes of one assertion on operands the compiler cannot fold, less the same loop with no assertion, from `tests/suite_bench.c`; three runs agree within 40 cycles in 2,000 passes.

| Suite time (cycles) | Whole run | Of which UART output | Without output |
|---|---|---|---|
| Proof suite 1 (91 tests, 7.1 kB of output) | 2,860,000 (119 ms) | 2,198,000 (308 cycles a character) | 662,000 (27.6 ms) |
| Hardware suite (12 tests) | 2,538,000 (106 ms) | 345,000 | 2,193,000 (it waits for the oscillator measurements) |

Start to ready: the image prints `#FRL READY` at power-on; the time was not measured separately. SysConfig warns that the actual baud rate differs from the 921,600 asked for; the host decoded every byte of the three runs of each suite without an error.

## Compared with a published size

No published size for Unity (or another C test framework) on a small microcontroller was found. Checked and containing none: ThrowTheSwitch's Unity page (it says only that Unity works from 8-bit parts to 64-bit); a 2026 comparison of Unity, Criterion and Check (no figures); the Unity-on-STM32F4 example repositories by elmot and binarymaker (a Cortex-M4 target named, no sizes). The figures above are therefore not compared with another source.

## The line

No unit-test framework and no Unity example were found in the MSPM0 SDK 2.11.00.07 for this board. What was done: Unity's source is used unchanged, with a board layer (UART output through `UNITY_OUTPUT_CHAR`, `UNITY_OUTPUT_START` waits for the host, `UNITY_OUTPUT_COMPLETE` reports and resets), a cycle counter on TIMG8 because SysTick does nothing on this chip, and a table-driven runner. Problems met and their fixes:

- The stock runner generator's stack array: 12 bytes of stack per test; replaced by a flash table (`host/gen_runner.py`).
- Default configuration with float: 1,856 bytes (1.8 kB) over the flash with the wide suite; float excluded.
- A linker error at the top of the ladder (text not kept): the stack sized to fill the RAM left the last RAM section 8 bytes short; `build.sh` now takes 8 bytes off and links again.
- The Mac and the chip print pointers and structure sizes differently (64-bit against 32-bit); the Mac build forces 32-bit widths, and the pointer-array tests of upstream's arrays file still differ on the Mac for that reason (see above).

Verdict: a real unit-test framework fits and stays useful in 16 kB and 1 kB, as long as float assertions are left out. The framework costs 915 bytes; the tests cost more than it does (58 bytes per test, 135 for the proof suite's average), and the UART, not Unity, dominates run time at 7 kB of output.

## If it does not work

- **`unresolved symbol UnityAssertGreaterOrLessFloat` at link time.** Cause: Unity v2.7.0 with `UNITY_EXCLUDE_FLOAT_PRINT` compiles out the functions behind `TEST_ASSERT_GREATER_THAN_FLOAT` and its relatives and `TEST_ASSERT_FLOAT_NOT_WITHIN` but keeps the macros. Fix: leave those assertions out, or use the no-float rung.
- **`UNITY_EXCLUDE_SETJMP` has no effect.** Cause: the configuration guide names it so, the code tests `UNITY_EXCLUDE_SETJMP_H`. Fix: use the `_H` name.
- **The image is over 16 kB on the default rung.** Cause: soft float and float printing, 1,856 bytes (1.8 kB) over with the proof suite. Fix: `RUNG=lean`.
- **A suite of tens of tests overflows 1 kB of RAM.** Cause: upstream's runner generator puts 12 bytes per test on the stack. Fix: `host/gen_runner.py` keeps the table in flash.
- **Link error: the last RAM section is 8 bytes short** (text not kept). Cause: the stack was sized to fill the RAM. Fix: `build.sh` takes 8 bytes off; use it as shipped.
- **Pointer and size lines differ between chip and Mac.** Cause: 64-bit Mac against 32-bit chip. Fix: `build_mac.sh` forces 32-bit widths.

## Changes to upstream and to checks

- No change to Unity's `src/`. Files kept from the repository are listed above; files not used (the Ruby tooling other than the runner generator, docs, examples, `extras/`) were not copied.
- The upstream runner generator is used only to compare names and line numbers; the runner built into the images is `host/gen_runner.py`.
- The tolerance of the cycle-counter test is 150 cycles, because the timer interrupt can add about 80 cycles inside the 30k-cycle window.

## Restore

To put the original image back, restore the read-back backup you took before flashing: `python3 tools/frl/frl.py restore <backup folder> --probe <serial>`.
