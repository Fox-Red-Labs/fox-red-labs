# Does liquid-dsp run on the LP-AM13E230 LaunchPad development kit?

Yes. Six blocks of liquid-dsp v1.8.4 (FIR and Kaiser design, Butterworth IIR, NCO and mixer, FFT, AGC, QPSK round trip) run on the Cortex-M33 in single-precision float. In each of 3 runs all 13 compared outputs agree with the same test file built on the Mac: normalized error at most 3.1e-07 against bounds of 1e-5 to 1e-4 (`EXPECTATION.txt`), and the QPSK hard decisions and symbol error count (10 of 390) are exactly equal. The image is 179.3 kB of flash. Proof: `logs/host-run1.txt` to `logs/host-run3.txt`. Rebuild: `ports/liquid-dsp/build.sh`.

Terms: [docs/vocab.md](../../docs/vocab.md), [FAQ.md](FAQ.md), [AGENTS.md](AGENTS.md). A **block** is one test. **Normalized error** is the largest difference between the board's and the Mac's output words, divided by the largest absolute Mac word in that block. A **cycle** is one tick of the core's DWT cycle counter (200 MHz, 5 ns). **AGC** is automatic gain control. liquid-dsp (jgaeddert/liquid-dsp, tag `v1.8.4`, commit `edae350e2973d706620608c7aeee7a91ca792219`, MIT license) is copied unmodified to `third-party/liquid-dsp/`; `logs/upstream-diff.txt` shows the copy against the tag printing nothing. 1 kB = 1,024 bytes.

## The board

| Part | Fact |
|---|---|
| Chip | AM13E23019, Arm Cortex-M33 with single-precision FPU at 200 MHz, 512 kB flash, 128 kB RAM (`am13e230/README.md`; `logs/host-run3.txt` prints `clk=200000000`) |
| Console | UC4, PA0 TX and PA1 RX, 2 Mbaud, text lines (`board/main.c` line 1) |
| Memory used | Image in the first flash bank; 32.0 kB heap and 24.0 kB stack reserved (`logs/size.txt`) |

## Ten-minute path

1. Back up the board's flash first (`am13e230/AGENTS.md`). Bench, terminal.
2. Build: `ports/liquid-dsp/build.sh`. You should see `built out-liquid-dsp/ld.out`.
3. Check and flash: `python3 tools/preflight_image.py am13e230 ports/liquid-dsp/out-liquid-dsp/ld.out --map ports/liquid-dsp/out-liquid-dsp/ld.map`, then `ports/liquid-dsp/flash.sh ports/liquid-dsp/out-liquid-dsp/ld.out <probe serial>`. You should see `SAFE: no check fired` and `Program verification successful`.
4. Run: `ports/liquid-dsp/host/run3.sh <probe serial> <scratch folder> <python with pyserial>`. You should see `run3: 13 of 13 blocks pass`.

No time was recorded for these steps. `build.sh` builds the 56 files in `sources.txt` and the test image with TI Arm Clang 5.1.1.LTS, `-O2 -ffp-contract=off`, and never touches a board. Written for the port, all in `board/`: `liquid.config.h` (the generated header, by hand: no logging, no SIMD), an empty `shim/unistd.h`, a 3-line `posix_memalign` over `memalign` in `shim.c`, and `ld_test.c`, one test file built unchanged for the chip and the Mac.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Outputs agreeing with the Mac build | 13 of 13 in each of 3 runs | normalized error at most 3.1e-07 (`iirfilt_rrrf`) | measured | `logs/host-run1.txt` to `host-run3.txt` |
| QPSK decisions and errors | equal on both sides: 390 of 390 decisions, 10 of 390 symbol errors | noise 0.65 per component | measured | `logs/host-run3.txt` |
| Flash | 179.3 kB | one 256 kB bank | measured | `logs/size.txt` |
| RAM reserved | RAM_S 82.7 kB, RAM_C 24.1 kB, heap 32.0 kB | map | measured | `logs/size.txt` |
| Repeatability | every cycle count identical in 3 runs and in the first run on an earlier image | `R` lines compared | measured | `logs/host-run1.txt` to `host-run3.txt`, `logs/first-run-before-libm-command.txt` |

Per block (run 3, `logs/host-run3.txt`; words equal bit for bit, error, cycles per unit):

| Block | Bit-equal | Error | Per unit |
|---|---|---|---|
| `firdes_kaiser` | 1 of 41 | 2.4e-07 | 1,324,031 per tap |
| `firfilt_rrrf`, 41 taps | 47 of 512 | 2.8e-07 | 423 per sample |
| `iirfilt_rrrf`, 6th order | 78 of 512 | 3.1e-07 | 132 per sample |
| `nco_crcf` mix up | 380 of 512 | 8.8e-08 | 68 per sample |
| `nco_crcf` mix down | 184 of 256 | 1.8e-07 | not timed |
| `fft_256` | 233 of 512 | 6.8e-08 | 1,298 per point |
| `fft_240` | 174 of 480 | 1.4e-07 | 1,039 per point |
| `agc_crcf` | 540 of 1,024 | 1.2e-07 | 8.1k per sample |
| QPSK matched filter | 115 of 820 | 2.2e-07 | 829 per symbol |
| QPSK shaped signal | 72 of 400 | 1.1e-07 | 975 per symbol |

The unequal words come from tables built with `sinf` and `cosf`, which the chip's C library and the Mac's round differently. Five costs miss their written ranges (`EXPECTATION.txt`): Kaiser 54.3 million cycles against 20,000 to 80,000, FIR 423 against 150 to 300, `fft_256` 1,298 against 300 to 700, AGC 8,068 against 150 to 600, QPSK interpolator 975 and matched filter 829 against 200 to 600.

## Why five blocks were slow

Each `double` operation is a call into the C runtime, because the FPU is single precision: 118 to about 1k cycles a call, and 4,783 for a double `log` (`logs/slow-diag-micro-run1.txt` lines 10 to 12 and 15). Counters on those calls, added by renaming symbols in copies of the object files (`VARIANT=diag`; no source file changes), show where the cycles go (`logs/slow-diag-summary.txt`, equal in 3 runs):

- AGC: `agc_crcf_get_rssi` calls the double `log10` on every sample (`agc.proto.c` lines 274 and 425). 512 calls at 6.9k cycles plus 5,632 runtime calls are 97 percent of 4.13 million cycles (line 17).
- Kaiser design: `liquid_lngammaf` calls the double `log` (`math.gamma.c` line 68). 10,240 calls at 4.6k cycles plus 41,212 runtime calls are 94 percent of 54.3 million cycles (line 5).
- 256-point FFT: liquid picks mixed radix, 16 by 16 (`fft_utilities.c` lines 54 to 62), and the DFT-16 codelet multiplies by double constants: 3,136 runtime calls, 265k of 332k cycles (line 13). For 240 points it is half (line 15).
- FIR and QPSK filters: no double call in either window (lines 7, 19, 20). The cost is the loop: two loads and one serial float add per tap, 6.90 cycles a tap, 4.49 with four partial sums (`logs/slow-diag-micro-run1.txt` lines 39 and 40). Code in flash or RAM_C runs alike with the cache on (lines 28, 30; wait states and cache: line 5), RAM_S loads take 2 cycles (line 34), RAM_C data is slower (line 29). The object code has no fused multiply-add and no vector instruction (`logs/slow-fir-loop.txt`).

Two fixes leave upstream untouched, as extra builds (`VARIANT=sp`, `VARIANT=fast`; the default build is unchanged). `sp` renames `log` and `log10` in liquid's objects to float shims (`board/sp_math.c`; single-precision accuracy). `fast` adds `-fassociative-math -fno-signed-zeros -fno-trapping-math -ffinite-math-only` to liquid's files. TI Arm Clang ignores `-fsingle-precision-constant`, `-ffast-math` leaves double math alone, and the linker rejects `--wrap` (`logs/slow-compiler-tests.txt`). Cycles per unit, 3 runs each, equal in all three (`logs/slow-variants-table.txt`, `logs/slow-size-variants.txt`):

| Block | default | sp | fast |
|---|---|---|---|
| `firdes_kaiser`, total | 54,285,289 | 11,521,552 | 10,527,935 |
| AGC, per sample | 8,068 | 1,665 | 1,677 |
| `firfilt_rrrf`, per sample | 423 | 419 | 411 |
| `fft_256`, per point | 1,298 | 1,304 | 1,201 |
| QPSK matched filter, per symbol | 829 | 837 | 816 |
| QPSK interpolator, per symbol | 975 | 1,043 | 909 |
| Flash, bytes | 183,640 | 182,232 | 164,184 |

All 13 outputs pass in every run of both variants: normalized error at most 3.07e-07 (`sp`) and 3.25e-07 (`fast`) (`logs/slow-variants-table.txt` lines 13 and 14); the `sp` Kaiser and AGC outputs have the default image's CRC (`logs/host-sp-run3.txt` lines 29 and 36, `logs/host-run3.txt`). Open: the AGC still makes 11 runtime calls a sample for its unsuffixed `1.0`; the FFT codelet and FIR loop need a source change (an `f` suffix, partial sums) this port does not make. The `sp` interpolator is 6.9 percent slower than the default; the cause was not traced. Misses in the prediction: `EXPECTATION-slow-blocks.txt`, addendum.

## If you see this

- `fatal error: 'unistd.h' file not found`: put the empty `board/shim/unistd.h` on the include path of the library files.
- `undefined symbol posix_memalign`: add the wrapper in `board/shim.c`.
- `Failed: Target is not halted` after `Program verification successful` from `flash.sh`: the image ran and 13 of 13 blocks passed afterwards (`logs/flash.txt`).
- `unexpected manufacturer ID in DID=0x00000000` on one `frl restore` attempt, or `Timeout waiting for flash command completion` on another (`logs/restore.txt`, `logs/restore-try2.txt`): write the backup with DSLite instead (`FAQ.md`, `logs/restore-readback.txt`).

More in `FAQ.md`.

## Limits

- Six blocks, one input each: one filter length, one FFT pair (256 and 240 points), one QPSK run of 400 symbols at one noise level. Nothing else in the library ran.
- Agreement is to a normalized error of at most 3.1e-07, not bit equality, against a Mac build with Apple's C library, not a second chip.
- One clock, one optimization (-O2); the heap peak was not measured.
- The restore after the runs needed DSLite (see `FAQ.md`); it did again after the slow-block runs (`logs/slow-restore-readback.txt`).

## Where these facts come from

Checked 2026-12-13 on a Mac with one LP-AM13E230 (Rev E2) and its XDS110 probe. Tools: TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, AM13E2x SDK 26.01.00.03, DSLite from CCStudio 21.0.1, pyserial 3.5, Apple clang on the Mac. Library: `third-party/liquid-dsp/SOURCE.md`. Data: `RESULTS-ROWS.csv`, `logs/`. Board notes: [`am13e230/AGENTS.md`](../../am13e230/AGENTS.md), [`am13e230/FAQ.md`](../../am13e230/FAQ.md).
