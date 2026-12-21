# 256-point FFT on ten TI boards: times, source, raw reports and scripts

Terms are defined where they first appear; the wider list is [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Raw reports: [EVIDENCE.md](EVIDENCE.md).

A floating-point unit (FPU) sets the float result. A 256-point complex FFT in 32-bit float takes 0.107 to 0.473 ms (12.8k to 32.6k CPU cycles) on the six boards with an FPU and 10.953 to 25.675 ms (822k to 884k cycles) on the four without one: at least 23 times the time and 25 times the cycles. The LAUNCHXL-F2800137 is fastest at 0.107 ms, the LP-AM13E230 next at 0.1168 ms.

You can build five of the ten programs from the files here with no board, repeat the output check on your computer, and read the raw report behind every number. There is a run script for four boards, and on 2026-12-20 it ran on all four. Four more programs (LP-AM13E230, LP-EM-CC35X1, LP-EM-CC2755P10, LP-EM-CC2340R5) now build through their board folders, and run scripts for those four and for the LAUNCHXL-F2800137 were written on 2026-12-20. All five ran that day, three loads each except the LP-EM-CC35X1 (one): the LAUNCHXL-F2800137 RAM image read the table's 0.107 ms, the LP-EM-CC2755P10 read 0.2240 to 0.2248 ms for f32 (table: 0.224), and the LP-EM-CC2340R5, the LP-AM13E230 and the LP-EM-CC35X1 read the table's values in all three formats. The F2800137 flash image has not been run on a board.

## Which format and board

- **Without an FPU (the MSPM0 boards and the CC2340R5), use q15**, 16-bit fixed point. It takes 72.1k to 80.9k cycles, 11 to 12 times fewer than float on the same board.
- **With an FPU, float costs little more.** On the five Cortex-M33 boards q15 is 1.4 to 1.5 times as fast as float, and q31 (32-bit fixed point) is slower than float.
- **Fastest:** the LAUNCHXL-F2800137 in float (0.107 ms), the LP-AM13E230 in q15 (0.0755 ms). Of the boards without an FPU, the two MSPM0G boards lead in q15 (0.918 ms each).

This page measures time only: no power, code size of your own program, or price.

## What the test does

An FFT (fast Fourier transform) turns a block of samples into the strength of each frequency in it. The test does one **complex** FFT of 256 points: 256 samples, each with a real and an imaginary part, which is 512 numbers, transformed in place. It runs in three number formats:

- **q15**: 16-bit fixed point, 15 fraction bits (1 LSB, the least significant bit, is 1/32,768 of full scale).
- **q31**: 32-bit fixed point, 31 fraction bits.
- **f32**: 32-bit float.

The call is CMSIS-DSP's `arm_cfft_q15`, `arm_cfft_q31` or `arm_cfft_f32` (CMSIS-DSP is Arm's signal-processing library), with the library's own twiddle tables (the sine and cosine values an FFT multiplies by) and bit reversal on, so the output is in natural order. The F2800137 uses TI's own C28x library instead (see below).

**Input.** A fixed pseudo-random generator (xorshift32) fills the buffer, the same code on the board and in the Python script that makes the reference. q15 samples are within plus or minus 16,384 (half scale); q31 within plus or minus 2^30; f32 is the q15 sequence divided by 32,768. [`tb_fft.c`](tb_fft.c) and [`mspm0/dsp_bench.c`](mspm0/dsp_bench.c) hold the generator.

**Scaling.** The q15 and q31 library functions divide the result by 256 (1/N) to keep it from overflowing, so the reference is the FFT divided by 256. The f32 function does not scale.

**What is timed.** Only the library call. The input is rewritten before each of 5 calls, outside the timer. The result is the fewest cycles of the 5, minus the cost of two back-to-back timer reads (0 to 48 cycles, printed in each report). A cycle is one tick of the CPU clock. The timer is SysTick, the CPU's own tick counter, on every Cortex-M0+ board and on the CC2755P10, CC1354P10-1 and CC35X1 (the CC35X1 adds the FreeRTOS tick count, because its DWT counter read 0). It is the DWT cycle counter on the MSPM33C321A and AM13E230, and CPU Timer 1 on the F2800137. All of them count CPU cycles. Time is cycles divided by the clock.

**How the output is checked.** The output is compared with a double-precision FFT of the same input made by numpy ([`gen_vectors.py`](gen_vectors.py), [`gen_f32.py`](gen_f32.py); the numbers are in [`vectors.h`](vectors.h) and [`vectors_f32.h`](vectors_f32.h)). q15 and q31 report the largest difference in LSB; f32 reports the largest difference divided by the largest reference value. The limits are 16 LSB (q15), 64 LSB (q31) and 1e-5 (f32). What the boards found:

| Format | Error found | Which boards |
|---|---|---|
| q15 | 4 LSB | the five Cortex-M33 boards |
| q15 | 6 LSB | the four Cortex-M0+ boards (the same as the C code on a computer) |
| q31 | 12 LSB | all nine boards |
| f32 | 1.38e-7 | all nine boards (the same as the C code on a computer) |
| f32 on the F2800137 | 5.4e-6 | its own input and its own error measure, see Limits |


## f32: ten boards, sorted by time

Cycles are the median run (the exact value is in EVIDENCE.md and in each row of `data/results/<board>.csv`, test `fft256`). Time is cycles divided by the clock.

| Board | Core | FPU | Clock | Compiler | Library and version | Time | Cycles | Runs | Raw report here | Build and rerun from this copy |
|---|---|---|--:|---|---|--:|--:|---|---|---|
| LAUNCHXL-F2800137 | C28x | Yes, 32-bit | 120 MHz | TI C2000 25.11.1.LTS, -O2 | TI FPU DSP library (`CFFT_f32`), C2000Ware 26.02.00.00 | 0.107 ms (RAM), 0.106 (flash) | 12.8k (flash 12.7k) | 1 per build, best of 5 inside; the row says 5 | Yes, RAM and flash | Build: yes. Run: RAM image ran 2026-12-20, three loads, 0.1068 ms each (RAM only); flash image not run (erases and writes flash) |
| LP-AM13E230 | Cortex-M33 | Yes | 200 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.10.0, prebuilt in AM13E2x SDK 26.01.00.03 | 0.1168 ms | 23.4k | 3 | Yes, 3 | Build: yes. Run: ran 2026-12-20, three runs, 0.1168 ms each (writes flash) |
| LP-EM-CC35X1 | Cortex-M33 | Yes | 160 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM33 SDK 1.04.00.00 | 0.1304 ms | 20.9k | The row says 2; 1 file | Yes, 1 file | Build: yes. Run: script written and run 2026-12-20, one run (writes the board's flash, which cannot be read back) |
| LP-MSPM33C321A | Cortex-M33 | Yes | 160 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM33 SDK 1.04.00.00 | 0.204 ms | 32.6k | 3 | Yes, 3 | Build: yes. Run script here |
| LP-EM-CC2755P10 | Cortex-M33 | Yes | 96 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM33 SDK 1.04.00.00 | 0.224 ms | 21.5k | 3 | Yes, 3 | Build: yes. Run: ran 2026-12-20, three loads, 0.2240 to 0.2248 ms (erases and writes flash) |
| LP-CC1354P10-1 | Cortex-M33 | Yes | 48 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM33 SDK 1.04.00.00 | 0.473 ms | 22.7k | 3 | Yes, 3 | No: stored values only |
| LP-MSPM0G5187 | Cortex-M0+ | No | 80 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM0 SDK 2.11.00.07 | 10.953 ms | 876k | 3 | Yes, 3 | Build: yes. Run script here |
| LP-MSPM0G3519 | Cortex-M0+ | No | 80 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM0 SDK 2.11.00.07 | 11.055 ms | 884k | The row says 3; 1 report | Yes, 1 | Build: yes. Run script here |
| LP-EM-CC2340R5 | Cortex-M0+ | No | 48 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM0 SDK 2.11.00.07 | 18.300 ms | 878k | 3 | Yes, 3 | Build: yes. Run: script written and run 2026-12-20 (erases and writes flash) |
| LP-MSPM0L1306 | Cortex-M0+ | No | 32 MHz | TI Arm Clang 5.1.1.LTS, -O3 | CMSIS-DSP 1.9.0, prebuilt in MSPM0 SDK 2.11.00.07 | 25.675 ms | 822k | 3 | Yes, 3 | Build: yes. Run script here |

Every value above equals its row in `data/results/<board>.csv` and is decoded again from the raw reports by `python3 portability/fft/run_fft.py --check`. The F2800137 row is a RAM build; its flash build is the row `f32-flash`. Not in the table: the LP-MSPM0C1104 (256 complex q15 points need 1 kB, all of its RAM) and the LP-MSPM0G3507 (not run).

## q15 and q31: nine boards

The F2800137 has no q15 or q31 run (its library is float only). Same method, same input and reference as the table above.

| Board | Core | Clock | q15 time | q15 cycles | q31 time | q31 cycles | Runs | Raw report here | Build here |
|---|---|--:|--:|--:|--:|--:|---|---|---|
| LP-AM13E230 | Cortex-M33 | 200 MHz | 0.0755 ms | 15.1k | 0.1358 ms | 27.2k | 3 | Yes, 3 | Yes |
| LP-EM-CC35X1 | Cortex-M33 | 160 MHz | 0.0923 ms | 14.8k | 0.1520 ms | 24.3k | The row says 2; 1 file | Yes, 1 file | Yes |
| LP-MSPM33C321A | Cortex-M33 | 160 MHz | 0.135 ms | 21.6k | 0.240 ms | 38.3k | 3 | Yes, 3 | Yes |
| LP-EM-CC2755P10 | Cortex-M33 | 96 MHz | 0.160 ms | 15.4k | 0.268 ms | 25.8k | 3 | Yes, 3 | Yes |
| LP-CC1354P10-1 | Cortex-M33 | 48 MHz | 0.340 ms | 16.3k | 0.558 ms | 26.8k | 3 | Yes, 3 | No |
| LP-MSPM0G5187 | Cortex-M0+ | 80 MHz | 0.918 ms | 73.4k | 3.273 ms | 262k | 3 | Yes, 3 | Yes |
| LP-MSPM0G3519 | Cortex-M0+ | 80 MHz | 0.918 ms | 73.4k | 3.215 ms | 257k | 3 | Yes, 3 | Yes |
| LP-EM-CC2340R5 | Cortex-M0+ | 48 MHz | 1.685 ms | 80.9k | 5.382 ms | 258k | 3 | Yes, 3 | Yes |
| LP-MSPM0L1306 | Cortex-M0+ | 32 MHz | 2.25 ms | 72.1k | 7.684 ms | 246k | 1 | Yes, 1 | Yes |

Compilers, libraries and versions are the same as in the f32 table for each board (q15 and q31 come from the same library files). The M33 libraries use the Cortex-M33 DSP instructions for q15 and q31; the M0+ library cannot, because that core has none.

## Four libraries, and what that means for the comparison

| Library | Boards | What it is |
|---|---|---|
| CMSIS-DSP 1.9.0, prebuilt for Cortex-M0, `arm_cortexM0l_math.a` | G3519, G5187, L1306, CC2340R5 | Plain C paths, built for a core with no DSP instructions and no FPU, so every float operation is a call into the compiler's software-float routines. |
| CMSIS-DSP 1.9.0, prebuilt for Cortex-M33, `arm_cortexM33_math.a` | MSPM33C321A, CC35X1, CC2755P10, CC1354P10-1 | The same sources with the DSP instructions and the single-precision FPU switched on. |
| CMSIS-DSP 1.10.0, prebuilt for Cortex-M33, `libCMSISDSP_m33_ti_arm_clang.a` | AM13E230 | A newer release, from that SDK. |
| TI C2000 FPU DSP library, `c28x_fpu_dsp_library_eabi.lib` | F2800137 | TI's own FFT for the C28x, not CMSIS-DSP; it uses its own twiddle table and a different input. |

The versions are read from each SDK's CMSIS-DSP source files (header `V1.9.0` of April 2021 in the MSPM0 and MSPM33 SDKs; `V1.10.0` in the AM13E2x SDK). The prebuilt archives themselves carry no version line, so the archive is the SDK's, and the version is that of the sources next to it.

What it means: a row measures a chip together with its library, not the core alone. Between the M0+ and M33 libraries the code differs, so the gap in f32 cycles (25 to 42 times between the 1.9.0 boards) is hardware float against software float and also a different build of the library. Between the M33 boards the library is one release except on the AM13E230, whose newer release may account for part of its cycle count. The four M33 boards with the same 1.9.0 library still differ in f32, from 20.9k to 32.6k cycles. On the MSPM33C321A the clock setting explains it: 22.9k cycles at 32 MHz with no flash wait state, 32.6k at 160 MHz with two. On the other boards the cause was not measured. (The 32 MHz values are the rows `f32-32mhz` and `q15-32mhz` in `data/results/mspm33c321a.csv`; their reports are not here.)

## Limits

- **One library per board family.** The F2800137, the M0+ boards, the M33 boards and the AM13E230 run different FFT code. The ranking is the whole chip with its library and compiler.
- **The F2800137 uses another test.** Its input is two tones and a step plus a tone in the imaginary part, computed on the chip in float; its error is relative to the largest output magnitude, found against numpy's double-precision FFT by [`c2000/check.py`](c2000/check.py). It is the same size (256 complex points) and the same statistic (best of 5 cycles), not the same input.
- **Time is not clock-normalized.** The table lists time at each board's own clock. The cycles column removes the clock, not the flash wait states (flash reads that take extra clock cycles at higher clocks) and caches: at 160 MHz the MSPM33C321A needs 2 wait states, the stored 32 MHz run needs none.
- **Best of 5.** The fastest of 5 calls hides a cold cache and flash. A first call in a real program can be slower.
- **Fewer reports than runs on three boards.** The CC35X1 rows say 2 runs and one file is kept. The MSPM0G3519 float row says 3 and one report is kept. The F2800137 rows say 5, which are the 5 calls inside one load. The L1306 q15 and q31 rows are one run each. Details are beside each report in [EVIDENCE.md](EVIDENCE.md).
- **Three reports name the wrong library.** The MSPM33C321A, AM13E230 and CC35X1 reports print the M0+ library's name, which is fixed text in the shared test. Those programs link the Cortex-M33 library.
- **The CC1354P10 is stored values only.** Its program sits in an SDK harness that is not in this folder. The AM13E230, CC35X1, CC2755P10 and CC2340R5 programs now build through their board folders (`am13e230/bench`, `cc35x1/bench/speed`, `cc2755p10/bench` and `cc2340r5/bench`; both CC boards take the test recipe from `cc2340r5/bench`), but the images that gave their rows were not kept, so the new builds are not shown to be equal to them.
- **No energy, no code size.** The figures cover time only. Flash and RAM of the programs here are in the build section.

## Build it

Run each command from the root of this repository. `frl` is this repository's board tool ([docs/frl.md](../../docs/frl.md)); the build finds its tools the way `frl` does (TI's install folders, or `FRL_MSPM0_SDK`, `FRL_MSPM33_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG`, `FRL_C2000WARE`, `FRL_C2000_CGT`). Output goes to `./out/fft/<board>/<image>/` (set `FFT_OUT` to move it).

| Board | Tools it needs |
|---|---|
| LP-MSPM0G3519, G5187, L1306 | TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.27.0 or newer |
| LP-MSPM33C321A | TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0 |
| LAUNCHXL-F2800137 | TI C2000 compiler 25.11.1.LTS, C2000Ware 26.02.00.00 |
| Host check | `clang` and the MSPM0 SDK |

```bash
portability/fft/build_fft.sh mspm0g3519        # also mspm0g5187, mspm0l1306: two images each, main (q15, q31) and f32
portability/fft/build_fft.sh mspm0g3519 f32    # one image
portability/fft/build_fft.sh mspm33c321a       # one image, every test
portability/fft/build_fft.sh f2800137 ram      # or flash
portability/fft/build_fft.sh am13e230          # needs the AM13E2x SDK 26.01.00.03
portability/fft/build_fft.sh cc2755p10         # also cc2340r5 (F3 SDK 9.21.00.36) and cc35x1
portability/fft/host_check.sh                  # no board: the same test on your computer
```

Each build prints the flash and RAM it uses and the first 16 hex digits of the SHA-256 of the image bytes (`fft.bin`; on the F2800137, `fft.txt`, the TI-TXT dump of the loaded sections). The RAM figure counts the reserved stack. Sizes built on 2026-12-19:

| Image | Flash | RAM |
|---|--:|--:|
| L1306 main / f32 | 34.0 kB / 12.9 kB | 3.1 kB |
| G3519 main / f32 | 35.8 kB / 14.6 kB | 4.2 kB |
| G5187 main / f32 | 35.5 kB / 14.4 kB | 4.1 kB |
| MSPM33C321A, every test | 89.4 kB | 14.0 kB |
| F2800137 RAM build | 0 | 30.4 kB (code and two FFT buffers in RAM) |
| F2800137 flash build | 6.0 kB | 24.8 kB |

`main` holds q15, q31, the other DSP tests and the harness; `f32` is the float FFT alone. A build does not touch a board. `host_check.sh` compiles the CMSIS-DSP C sources from your SDK with [`tb_fft.c`](tb_fft.c) and a stand-in harness, runs the program and prints every row with its error; the cycle counts it prints are fake. In each note, `maxerr` is the error found and `mac_c_code` is the error the library's C code gives on a computer.

## Run it on a board you own

Running replaces the program on the board. Back it up first, and put it back afterwards.

1. Find your probe: `python3 tools/frl/frl.py detect` (needs Python 3 and the board plugged in). It prints the probe's serial.
2. Back up the board: `python3 tools/frl/frl.py backup --board mspm0g3519 --probe <serial>` (needs `frl` and TI's OpenOCD or DSLite for the chip). Keep the backup folder it prints ([docs/frl.md](../../docs/frl.md)).
3. Build the image (above).
4. Run it: `FRL_PROBE=<serial> python3 portability/fft/run_fft.py mspm0g3519 out/fft/mspm0g3519/f32 out/run/g3519-fft`. It exits at once if `FRL_PROBE` is not set. It needs Python 3, TI Arm Clang's `tiarmnm` (to find the result variable in the image), OpenOCD for the MSPM0 boards and DSLite (from CCStudio or UniFlash) for the G3519, G5187 and MSPM33C321A. Each of its runs loads the image, waits 15 seconds, reads the result and prints one line, for example `R,fft,mspm0g3519,f32,f32_cycles=884407,f32_ms=11.0551,cpu_hz=80000000`. The raw words (MSPM0) or the report text (MSPM33C321A) go to `out/run/g3519-fft.run<k>.txt`.
5. Compare the cycles with the table. The stored runs of one board repeat to the cycle on the MSPM0, MSPM33C321A and AM13E230 boards and within 0.4 percent on the CC2755P10 (21,501 to 21,576). If no line appears, the program did not finish: run again with a longer wait, the fifth argument in seconds.
6. Put your program back: `python3 tools/frl/frl.py restore "<backup folder>" --probe <serial>`.

Five boards have a run path that was written on 2026-12-20. All five ran that day: the F2800137 RAM image, the CC2755P10, the CC2340R5, the AM13E230 and the CC35X1 (results under the table). The F2800137 flash image has not been run on a board, so treat it as untested until someone runs it. Each takes the same arguments as step 4, with the board's own build folder:

| Board | Build folder | What a run does to the board |
|---|---|---|
| LAUNCHXL-F2800137 | `out/fft/f2800137/ram` or `.../flash` | CCStudio scripting (`portability/c2000-run`, CCStudio 20 or later) loads the image and reads `r_cfft256`. The RAM image touches RAM only. The flash image erases the main-flash sectors it covers and writes the image there |
| LP-AM13E230 | `out/am13e230/fft-O3` | The first run erases and writes the main-flash sectors the image covers; later runs only reset the board and read the result from RAM |
| LP-EM-CC2755P10, LP-EM-CC2340R5 | `out/fft/cc2755p10/fft` | DSLite erases the flash, writes the image and starts it, three times by default; the report comes back on the board's serial port |
| LP-EM-CC35X1 | `out/fft/cc35x1/fft-O3` | TI's Wi-Fi Toolbox writes the signed image into the board's flash and the board is reset. The image does not start the radio. This board's flash cannot be read back, so no backup can be taken and nothing can put the old program back: keep your own signed image to reload. Until 2026-12-20 the image check (`tools/preflight_image.py`) refused this image, because it read the vector table at the wrong address for this board's flash layout. The check is fixed and passes the image, and the script no longer stops there |

Except on the CC35X1, back the board up first and put your program back afterwards, as in steps 2 and 6: none of these restores it.

On 2026-12-20, three loads each (one on the CC35X1):

- **LAUNCHXL-F2800137, RAM image:** 12.8k cycles (12818) and 0.1068 ms in every load, against the table's 0.107 ms, in 16 seconds in all. The run wrote RAM only.
- **LP-EM-CC2755P10:** f32 0.2248, 0.2241 and 0.2240 ms (table: 0.224); q15 0.1604, 0.1605 and 0.1604 ms (table: 0.160); q31 0.2685, 0.2685 and 0.2686 ms (table: 0.268), in 31 seconds in all. The board was backed up first and restored afterwards with `frl restore`; the read-back matched except one settings sector that the restored program rewrites itself.
- **LP-EM-CC2340R5:** f32 878k cycles (878416) and 18.3003 ms, q15 80.9k cycles (80887) and 1.6851 ms, q31 258k cycles (258324) and 5.3818 ms, the same in every load and equal to the table. The board was backed up first and restored afterwards with `frl restore`; the boot configuration read back equal to the backup, and main flash matched except one settings sector that the restored program rewrites itself.
- **LP-AM13E230:** q15 15.1k cycles (15090) and 0.0755 ms, q31 27.2k cycles (27163) and 0.1358 ms, f32 23.4k cycles (23350) and 0.1168 ms, the same in every run and equal to the table, in 57 seconds in all. The pre-flash check (`tools/preflight_image.py`) raised nothing on the image. The board was backed up first and restored afterwards, with the main-flash read-back equal to the backup.
- **LP-EM-CC35X1:** one run of the -O3 image: f32 20.9k cycles (20859) and 0.1304 ms, q15 14.8k cycles (14771) and 0.0923 ms, q31 24.3k cycles (24325) and 0.1520 ms at 160 MHz, equal to the table, in 114 seconds including the programming step. Before the run the board held another program. Afterwards that program's saved signed bundle was programmed back with the Toolbox, and the console printed its start-up lines again. The board cannot be read back, so that is a reprogram from the saved bundle seen starting, not a byte-for-byte comparison. No erase of the whole flash was run.

The logs of these five runs are not in EVIDENCE.md. The stored reports show the values to expect. `python3 portability/fft/run_fft.py --check` needs no board and no tools beyond Python 3.

On the LP-MSPM0G3519, LP-MSPM33C321A and LP-MSPM0L1306 the run script ran on 2026-12-20, three runs each, every run giving the same cycle count. The LP-MSPM0G3519 and the LP-MSPM33C321A read the table's values in all three formats. The LP-MSPM0L1306 read the table's f32 value, 2.20 ms for q15 (table: 2.25) and 7.67 ms for q31 (table: 7.684); the cause of the q15 difference of 2 percent is not found. On the LP-MSPM0G5187 it ran the same day, three runs of each of the two images, every run giving the same cycle count: q15 73.4k cycles (73424) and 0.9178 ms, q31 262k cycles (261832) and 3.2729 ms, f32 876k cycles (876261) and 10.9533 ms, the table's values. The pre-flash check (`tools/preflight_image.py`) warned on both images that they build the address of the PA20 (SWCLK) pin control register, 0x40428050; the board ran and answered the probe afterwards. The board was backed up first and restored afterwards, with main flash and NONMAIN read back equal to the backup.

## What is here

| Path | What |
|---|---|
| `tb_fft.c`, `tb.h` | The shared test (q15, q31, f32 and the other CMSIS-DSP tests) and its harness interface; six boards (CC2340R5, CC1354P10-1, CC2755P10, CC35X1, MSPM33C321A, AM13E230) ran this file |
| `tb_m33.c` | The MSPM33C321A harness: DWT cycle counter, report kept in RAM |
| `tb_host.c`, `host_check.sh` | The computer-side harness and script |
| `mspm0/dsp_bench.c`, `dsp_bench.h`, `main.c` | The program for the G3519, G5187 and L1306: the same tests and inputs, results in a RAM table |
| `vectors.h`, `vectors_f32.h`, `gen_vectors.py`, `gen_f32.py` | Reference answers and the scripts that make them (numpy) |
| `boards/fft_g3519.syscfg`, `fft_g5187.syscfg` | SysConfig files for the two G boards: 80 MHz clock, one UART. The L1306 uses TI's `gpio_toggle_output` example file, unedited, for its 32 MHz clock |
| `c2000/main.c`, `dsp_ram.cmd`, `dsp_flash.cmd`, `check.py` | The F2800137 program, its two linker files and the host accuracy check |
| `build_fft.sh` | One build script for five boards |
| `run_fft.py` | `--check` decodes EVIDENCE.md; with a board, runs an image |
| `EVIDENCE.md` | The raw reports |

The AM13E230 and CC programs are the shared `tb_fft.c` built in their own SDK harnesses. Those harnesses are in the board folders, not here, and `build_fft.sh` calls them for the AM13E230, CC35X1, CC2755P10 and CC2340R5.

## What was checked

Built on macOS 26.5 (Apple Silicon), 2026-12-19; no board was used. "Equal" means the image bytes match.

| Image | Compared with | Result |
|---|---|---|
| L1306, main and f32 | the stored image that gave the numbers (for q15 and q31, the build made after them, with one more test) | equal |
| F2800137, RAM and flash | the stored images that gave the numbers | equal |
| G3519 and G5187, main and f32 | a fresh build of the original sources; no image of the runs was kept | equal |
| MSPM33C321A | a fresh build of the original sources; no image of the runs was kept | same size, 327 bytes differ |

The 327 bytes are in the text strings and the addresses that point to them; the test code itself is the same. The cause was not found.

The output check on a computer passes all 11 tests, and `run_fft.py --check` finds all 29 values equal to their rows. The CC1354P10 was not built. The AM13E230, CC35X1, CC2755P10 and CC2340R5 were built on 2026-12-20; what each build printed is in `logs/build-<board>.txt`, for example logs/build-am13e230.txt. No stored image exists to compare them with. The CC2340R5 build's flash and RAM (100.9 kB and 13.4 kB) are the same byte counts as the `fft`, O3 row in `cc2340r5/bench/README.md`.
