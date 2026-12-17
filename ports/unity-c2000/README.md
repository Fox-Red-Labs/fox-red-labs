# Does Unity run on the LAUNCHXL-F2800137 with its 16-bit char, and what breaks?

Yes. Unity v2.7.0, the C unit-test framework by ThrowTheSwitch (upstream source plus a 4-hunk patch), runs its self-check suite on the LAUNCHXL-F2800137: 117 tests, 77 meant to fail and 3 ignored, and every test gives the Mac's result in each of 3 resets. Stock Unity gets 5 of the 117 wrong, all 8-bit assertions. A second suite of 53 "16-bit char trap" tests covers 18 traps that 8-bit-byte code hits on this chip, each with the naive code's result and its fix asserted, and passes 53 of 53 on the chip in 3 resets and on the Mac. The recommended `board/unity_config.h` is 7 settings.

Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md), this folder's [FAQ](FAQ.md). **Octet** is an 8-bit value; on this chip a C `char` is 16 bits, so an octet sits in one 16-bit word and `sizeof` counts words. **Rung** is one build with a single setting changed. **Trap** is code that is right on an 8-bit-byte machine and wrong here. 1 kB = 1,024 bytes. Checked 2026-12-13 with C2000 compiler cl2000 25.11.1.LTS (`--abi=eabi`, `-ml`), C2000Ware 26.02.00.00, CCStudio 21.0.1, Unity v2.7.0 (`third-party/unity`), pyserial 3.5 (`logs/versions.txt`).

## The board

| Part | Fact |
|---|---|
| Chip | TMS320F2800137, C28x CPU at 120 MHz with an FPU; 256 kB flash, 36 kB RAM (`c2000-launchpad/README.md`) |
| Debugger | Onboard XDS110 probe, 2-pin cJTAG (`c2000-launchpad/README.md`) |
| Console | SCI-A on GPIO28 (RX) and GPIO29 (TX), 115200 8N1, through the probe's first serial port (`board/board.c`) |
| Types | `CHAR_BIT` 16; in chars: int 1, long 2, long long 4, float 2, double 4, pointer 2 (`logs/run1-suite_check.txt`, `#SIZE` lines) |

## Ten-minute path

1. Back up the flash: `python3 tools/frl/frl.py backup --board f2800137 --probe <probe serial>` (the serial number that `frl detect` lists) (`logs/backup.txt`). Run it in a terminal with the board connected.
2. Build: `cd ports/unity-c2000 && PATCH=1 bash build.sh`. You should see `suite_check-default-patched flash_words=18502`.
3. Write, reset and capture: `PROBE=<probe serial> PATCH=1 bash flash_run.sh logs/run`. You should see `verifyBinaryProgram: ok`, `readback equal to image` (printed by `flash_run.sh`, not kept in a log) and, in the log, `117 Tests 77 Failures 3 Ignored`.
4. Grade: `python3 host/check_run.py --suite suite_check --variant patched --mac logs/mac-suite_check.txt logs/run1-suite_check.txt logs/run2-suite_check.txt logs/run3-suite_check.txt`. You should see `ALL CHECKS HELD`.
5. For the trap suite add `SUITE=suite_traps` to steps 2 to 4 (expect `53 Tests 0 Failures 0 Ignored`).

## One-command build

`PATCH=1 bash build.sh` builds `out/suite_check-default-patched/unity.out`; `SUITE=suite_traps` builds the other suite; `bash host/run_all.sh` is the whole logged sequence. Build only, no board. A build takes about 4 s (`logs/versions.txt`).

## The configuration

`board/unity_config.h` sets seven things. Each value is printed by the chip at the start of every run (`#SIZE` lines, `logs/run1-suite_check.txt`).

| Setting | Value | Why |
|---|---|---|
| `UNITY_INT_WIDTH` | 16 | `UINT_MAX` prints 0000FFFF, sizeof int is 1 char. 32 stops the run with no summary (`logs/rung-int-width-32-suite_check.txt`) |
| `UNITY_LONG_WIDTH` | 32 | `ULONG_MAX` FFFFFFFF, sizeof long 2 chars. 64 ignores the high word of 64-bit compares (`logs/rung-long-width-64-suite_check.txt`) |
| `UNITY_POINTER_WIDTH` | 32 | sizeof pointer 2 chars; a flash constant prints at 00086505. 16 calls 0x82345 and 0x92345 equal (`logs/rung-ptr-width-16-suite_check.txt`) |
| `UNITY_SUPPORT_64` | on | sizeof long long 4 chars; not switched on by Unity itself when long is 32 bits. Costs 5.5 kB (`logs/rungs-summary.txt`, `logs/rung-no-64-suite_check.txt`) |
| `UNITY_INCLUDE_DOUBLE` | on, type left at `double` | DBL_MANT_DIG 53 under `--abi=eabi`. Costs 2.9 kB (`logs/rungs-summary.txt`, `logs/rung-no-double-suite_check.txt`) |
| `UNITY_INCLUDE_PRINT_FORMATTED` | on | `TEST_PRINTF` with `%ld`, `%lu`, `%c` and `%lX` prints right (`logs/run1-suite_check.txt`, `test_PASS_printf_long_and_char`) |
| `UNITY_OUTPUT_CHAR`, `UNITY_OUTPUT_FLUSH` | `board_putc`, `board_flush` | SCI-A, `board/board.c` |

Unity's own guess (the `auto-widths` rung) gives the same three widths, and 117 of 117 tests behave as named (`logs/rung-auto-widths-suite_check.txt`).

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Self-check suite, patched Unity | 117 tests, 37 passed, 77 failed as meant, 3 ignored; same result as the Mac for every test, in each of 3 resets | 801 of 801 host checks | measured | `logs/run1-suite_check.txt` to `run3-suite_check.txt`, `logs/grade-suite_check.txt` |
| Self-check suite, stock Unity | 5 of 117 give the wrong answer (8-bit macros) | 1 reset | measured | `logs/stock-run1-suite_check.txt`, `logs/grade-stock-suite_check.txt` |
| Trap suite | 53 of 53 pass, in each of 3 resets and on the Mac | 417 of 417 host checks | measured | `logs/run1-suite_traps.txt` to `run3-suite_traps.txt`, `logs/grade-suite_traps.txt` |
| Flash, self-check suite | 36.1 kB (flash_words=18502) | `-O2`, with 64-bit, double, float and TEST_PRINTF on | measured | `logs/size-suite_check.txt`, `logs/sections.txt` |
| Flash, trap suite | 28.5 kB (flash_words=14574), includes snprintf | same | measured | `logs/size-suite_traps.txt` |
| RAM | 4.4 kB: 220 bytes of data, 176 bytes of code run from RAM, and 4 kB (words=2048) of stack the linker reserves; stack use not measured | self-check suite | measured | `logs/size-suite_check.txt`, `logs/sections.txt` |
| Width rungs | 7 builds run once each; 4 give wrong answers or no summary | one setting changed per rung | measured | `logs/rungs-summary.txt` |

## What the port changes, and the problems it hit

The port is a board layer (SCI-A output, a report of the type sizes), a runner that writes a flash table, two suites and `patches/unity-c28x.patch`. Unity compiles with cl2000 with no error and 5 warnings in the test file (`logs/build-warnings.txt`).

1. **8-bit assertions compare 16-bit values.** `TEST_ASSERT_EQUAL_UINT8`, `_HEX8`, `_INT8` and `_CHAR` cast to a 16-bit `unsigned char`, which does not cut to 8 bits, so 0x1FF and 0xFF are unequal. The patch masks first (`unity_internals.h`, macros `UNITY_CAST_UINT8` and `UNITY_CAST_INT8`).
2. **Array compares are right already.** Unity steps arrays with `sizeof` of the element type and masks 8-bit elements itself (`logs/stock-run1-suite_check.txt`, `test_PASS_uint8_array_elements_above_255_are_cut`).
3. **Failure messages count chars.** "Byte 2" in a memory mismatch is the third 16-bit word, where the Mac says Byte 4.
4. **Output differs only where widths differ.** 16-bit bit masks print 16 characters, and `40000` in an `int` array wraps to -25536; 7 tests have equal results and different text (`logs/grade-suite_check.txt`); the eighth is the "Byte 2" test above.
5. **`double` is 64 bits under `--abi=eabi`.** It is 32 bits only under `--abi=coffabi` (`logs/compile-probes.txt`).
6. **cl2000 has no `packed` and no `uint8_t`.** `__attribute__((packed))` gives `invalid attribute for "struct a"`, `#pragma pack` is ignored, `uint8_t` is undefined (`logs/compile-probes.txt`).
7. **The traps.** 53 tests in `tests/suite_traps.c` cover 18 traps, each with the naive code's real result on the chip asserted next to the fix: sizeof as octets, memcpy of a value, memcpy and memcmp counts, `uint8_t` missing and an octet that does not wrap, casts to 8 bits, the first octet read through a pointer, 16-bit `int` arithmetic (`x * 1000U`, sums), printf `%d` with a long, struct layout, `#pragma pack`, bit-fields, char signedness, a shift by 24, a string read as a word, CRC and checksum over a `uint32_t`, and Unity's own 8-bit cast. 10 `_works` tests show what does not break (for example double is 64 bits and `memmove` on an octet array). Each trap is in `FAQ.md`.

## If you see this

- `Expected 511 Was 255` from an 8-bit assertion: stock Unity; apply `patches/unity-c28x.patch` (`logs/stock-run1-suite_check.txt`).
- `error: invalid attribute for "struct a"`: cl2000 does not take `packed`; serialize by octet (`logs/compile-probes.txt`).
- No lines on the serial port: the port must be open before the reset; use `flash_run.sh`.
- No summary line after you change a width: put the three widths back to 16, 32 and 32.

More in `FAQ.md`.

## Limits

One board, one probe, `-O2` only, `--abi=eabi` only; a `--abi=coffabi` build was compiled (a size probe), not linked or run. Stack use was not measured. Unity's own test suite was not run. The traps assert this compiler's behavior for undefined code (a shift by 24 gives 0 here); they are not a statement about the C standard. Only SCI-A output was tested, no interrupts, no timer. After the logged runs, `flash_run.sh`, `host/capture.py` and `host/flash.js` changed; they then ran once on the board: programmed, `verifyBinaryProgram: ok`, `readback equal to image`, and `117 Tests 77 Failures 3 Ignored` in each of 3 captures (`logs/reader-steps-check.txt`).

## Where these facts come from

Machine: a Mac, CCStudio 21.0.1 scripting runner, one LAUNCHXL-F2800137 on one XDS110 probe, 2026-12-13. Expectation written before the first board run, with three dated addenda: `EXPECTATION.txt`. Data: `RESULTS-ROWS.csv`, `logs/`. Backup and restore: `logs/backup.txt`, `logs/restore.txt`. See also `AGENTS.md`, `FAQ.md`, `../unity/README.md` (the Arm port), `../canopennode-c2000/README.md` (the first C28x port of an 8-bit-char stack).
