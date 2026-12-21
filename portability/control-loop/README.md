# Highest control-loop rate on nine TI boards: numbers, source, raw reports and scripts

Terms are defined where they first appear; the wider list is [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Raw reports: [EVIDENCE.md](EVIDENCE.md).

A floating-point unit decides the ranking. The four boards with one hold a motor-control loop at 46 to 209 kHz; the five without one hold 1.8 to 4.3 kHz, because every float operation, sine and cosine is then a library call. The LAUNCHXL-F2800137 is first at 209.42 kHz and the LP-MSPM33C321A second at 177.98.

You can build eight of the nine with no board: six from the files here, and the LP-EM-CC2755P10 and LP-EM-CC2340R5 through their board folders. There is a run script for the same eight. On 2026-12-20 it ran on six of them: the LP-MSPM0L1306 read 1.83 to 1.85 kHz in five runs over two sessions (table: 1.83), and one more run did not finish its sweep; the LP-MSPM33C321A read 176.99, 177.98 and 176.99 kHz, a median 0.6 percent under the table's 177.98; the LP-EM-CC2755P10 read 90.06, 90.40 and 90.23 kHz (table: 90.23); the LAUNCHXL-F2800137 read 204.78 kHz in each of three loads, 2.2 percent under the table's 209.42, and the cause is not found; the LP-MSPM0G5187 read 4.24, 4.24 and 4.28 kHz (table: 4.28); the LP-EM-CC2340R5 read 2.48 kHz in each of three loads, against the table's 2.42, and that difference has not been looked into. On the LP-MSPM0G3519 it was loaded three times the same day and no load finished its sweep: that image stopped in its clock set-up, the build was changed afterwards (the wait for the clock-good flags is off), and the changed image has not been run. On the LP-MSPM0G3507 the script has not been run on a board.

## What the test does

A control loop for a motor drive does the same job every PWM period: a timer fires, the ADC samples a current, the CPU computes new duty cycles, and the PWM timer takes them. The program here runs that loop with one step of field-oriented control ([foc.c](foc.c), 41 lines of plain C: a Clarke and a Park transform, two proportional-integral (PI) controllers, an inverse Park transform and space-vector PWM, in single-precision float, using the C library's `sinf` and `cosf`).

The program runs one trial at a chosen period: 1,000 periods, each started by the timer's zero event, which starts an ADC conversion. The ADC interrupt reads the sample, runs one FOC step with an angle of 0.01 radian times the interrupt count (so 0 to 10 radian over the trial), writes the new duty and returns. A period is missed when:

- its interrupt does not run (it starts more than 1.5 periods after the one before),
- its duty lands after the period has ended, or
- the ADC overwrites a result nobody has read.

The sweep (`fom_sweep()` in [portability/fom/fom.h](../fom/fom.h), run on the chip itself) starts at 10 kHz, halves the period while trials pass, searches to one timer count, then confirms with two more trials. **Highest rate** is the timer clock divided by the shortest period that held, so the unit is a timer count and no host clock is involved. The result is a 48-word array in RAM, `fom`, that a debugger reads.

The ADC input pin is not connected, so the sample is noise; the arithmetic does not depend on its value. Code runs from flash on every board.

## The nine boards, -O2, C library math

Three runs each. "Cycles a period" is clock divided by highest rate, the CPU cycles one loop takes at the limit (it includes interrupt entry and the ADC); it shows what the float arithmetic costs without the clock in the way.

| Board | Core | Floating-point unit | Clock | Compiler | Highest rate, median of 3 | Cycles a period | Runs (kHz) | Raw report here | Build and rerun from this copy |
|---|---|---|--:|---|--:|--:|---|---|---|
| LAUNCHXL-F2800137 | C28x | Yes, 32-bit | 120 MHz | TI C2000 25.11.1.LTS | 209.42 | 573 | 209.42 209.42 207.61 | Yes, three runs | Build: yes. Run: ran 2026-12-20, three loads, 204.78 each (erases and writes flash) |
| LP-MSPM33C321A | Cortex-M33 | Yes | 160 MHz | TI Arm Clang 5.1.1.LTS | 177.98 | 899 | 177.98 177.98 177.98 | Yes, three runs | Build: yes. Run script here |
| LP-EM-CC2755P10 | Cortex-M33 | Yes | 96 MHz | TI Arm Clang 5.1.1.LTS | 90.23 | 1,064 | 90.23 91.25 90.06 | Yes, three runs | Build: yes. Run: ran 2026-12-20, three loads, 90.06 to 90.40 (erases and writes flash) |
| LP-CC1354P10-1 | Cortex-M33 | Yes | 48 MHz | TI Arm Clang 5.1.1 | 46.20 | 1,039 | 46.20 46.20 46.20 | Yes, three runs | No: stored values only |
| LP-MSPM0G3519 | Cortex-M0+ | No | 80 MHz | TI Arm Clang 5.1.1.LTS | 4.29 | 18,648 | 4.29 4.29 4.25 | Yes, three runs | Build: yes. Run script here |
| LP-MSPM0G5187 | Cortex-M0+ | No | 80 MHz | TI Arm Clang 5.1.1.LTS | 4.28 | 18,692 | 4.24 4.28 4.28 | Yes, three runs | Build: yes. Run script here |
| LP-MSPM0G3507 | Cortex-M0+ | No | 80 MHz | TI Arm Clang 5.1.1.LTS | 4.26 | 18,779 | 4.31 4.26 4.26 | Yes, three runs | Build: yes. Run script here |
| LP-EM-CC2340R5 | Cortex-M0+ | No | 48 MHz | TI Arm Clang 5.1.1.LTS | 2.42 | 19,835 | 2.42 2.42 2.45 | Yes, three runs | Build: yes. Run: script written and run 2026-12-20 (erases and writes flash) |
| LP-MSPM0L1306 | Cortex-M0+ | No | 32 MHz | TI Arm Clang 5.1.1.LTS | 1.83 | 17,486 | 1.83 1.83 1.85 | Yes, three runs | Build: yes. Run script here |

Every value above equals its row in `data/results/<board>.csv` (test `control_loop_max_rate`) and is decoded again from the raw reports by `python3 portability/control-loop/run_control.py --check`. Rows that exist for other builds are not in the table: -O3 and -Os on the CC2755P10 (93.75 and 90.91 kHz), -O3 on the CC1354P10 (45.80), -O3 and -Os on the CC2340R5 (2.43 and 2.48), -O3 on the three MSPM0 G boards (4.24 to 4.26) and the L1306 (1.83), and, for the F2800137, a build with the chip's trigonometric unit (TMU, hardware sine, cosine and divide) that holds 301.51 kHz from flash and 336.13 kHz from RAM. None of them changes the order.

What the cycles show. The five boards without a floating-point unit need 17,486 to 19.8k cycles a period, where the four with one need 573 to 1,064: about 16 to 35 times as many. Inside the soft-float group the clock sets most of the order, but the L1306 at 32 MHz needs fewer cycles than the G3519 at 80 MHz (17,486 against 18,648), so cycles move the order by a few percent.

## Limits

- **Hardware float against software float.** A board with a floating-point unit and a board without it do different arithmetic for the same C source. The ranking above is a ranking of the whole chip with its compiler's library, not of the cores' integer speed. The lab also ran fixed-point and math-accelerator builds on the MSPM0 boards (up to 70.8 kHz on the G3507); those rows are not in this table and their sources are not here.
- **The F2800137 row is its C library from flash.** With its trigonometric unit it is faster (301.51 kHz from flash). The C-library build is the one that compares with the other boards, which have no such unit.
- **The ADC input floats.** The sources and rows say nothing is wired to it on the MSPM0 G boards and L1306 (PA25), the MSPM33C321A (PA24), the F2800137 (A6) and the CC2755P10 (DIO23); the CC1354P10 and CC2340R5 rows do not say. A real current sense would change the sample, not the number of cycles, but nobody measured a connected input.
- **Two compilers, with different C libraries.** The F2800137 uses TI's C2000 compiler; the other eight use TI Arm Clang 5.1.1. Their `sinf` and `cosf` are different code.
- **The angle matters.** Above 7.07 radian the C library's `sinf` and `cosf` take a longer path, about 30 percent more instructions per FOC step (found by emulating them on the G3507). The sweep runs to 10 radian, so the rates include that slower path. A loop that keeps its angle within one turn would run faster.
- **Rate against CPU time.** On the G3519 the lab's load pass finds about 15.6k cycles of CPU time per interrupt, which alone would allow 5.1 kHz, where the sweep holds 4.3 kHz. The difference is latency and the ADC, not CPU time, and it was not broken down further.
- **The CC2755P10 report says "no FPU", and that line is wrong.** It is fixed text in a test file shared with the CC2340R5. The CC2755P10 and CC1354P10 images were built for hardware floating point (`-mfloat-abi=hard -mfpu=fpv5-sp-d16`).
- **The CC1354P10 is stored values only.** Its program, SDK and build harness are not in this folder, so nothing about it was rebuilt here. The CC2755P10 and CC2340R5 now build with the F3 SDK 9.21.00.36. Each takes its sources and SysConfig files from its own folder (`cc2755p10/bench`, `cc2340r5/bench`), and both take the test recipe and harness from `cc2340r5/bench`. The images that gave their rows were not kept, so the new builds are not shown to be equal to them: at -O2 they use 47.9 and 45.6 kB of flash (logs/build-cc2755p10.txt, logs/build-cc2340r5.txt), against 47.7 and 40.7 kB recorded for earlier builds of the same test. The CC1354P10 report also records a failed CPU-load line (`cpu_load_math ... FAIL`) from the same image; that is a different figure and does not touch the rate.

## Build it

Run each command from the root of this repository. `frl` is this repository's board tool ([docs/frl.md](../../docs/frl.md)); the build finds its tools the way `frl` does (TI's install folders, or `FRL_MSPM0_SDK`, `FRL_MSPM33_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG`, `FRL_C2000WARE`, `FRL_C2000_CGT`). Output goes to `./out/control/<board>/` (set `CTRL_OUT` to move it).

| Board | Tools it needs |
|---|---|
| LP-MSPM0G3519, G5187, G3507, L1306 | TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.27 or newer |
| LP-MSPM33C321A | TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0, `make` |
| LAUNCHXL-F2800137 | TI C2000 compiler 25.11.1.LTS, C2000Ware 26.02.00.00 |
| LP-EM-CC2755P10, LP-EM-CC2340R5 | TI Arm Clang 5.1.1.LTS, F3 SDK 9.21.00.36, SysConfig (the script asks for 1.26.3; 1.28.1 was used here) |

```bash
portability/control-loop/build_control.sh mspm0g3519          # also mspm0g5187, mspm0g3507, mspm0l1306: -O2, -O3 and -Os
portability/control-loop/build_control.sh mspm0g3519 O2       # one level only
portability/control-loop/build_control.sh mspm33c321a O2      # TI's HSADC example with our program and SysConfig file
portability/control-loop/build_control.sh f2800137 sw         # or tmu
portability/control-loop/build_control.sh cc2755p10 O2       # also cc2340r5: needs the F3 SDK 9.21.00.36
```

Each build prints the flash and RAM it uses and the first 16 hex digits of the SHA-256 of the image bytes (`ctrl.bin`; on the F2800137, `ctrl.txt`, the TI-TXT dump of the loaded sections). The row for each board is the -O2 build.

A build does not touch a board. The `fom.h` harness has a host self-test (`portability/fom/host_test.sh`).

## Run it on a board you own

Running replaces the program on the board. Back it up first, and put it back afterwards.

1. Find your probe: `python3 tools/frl/frl.py detect` (needs Python 3 and the board plugged in). It prints the probe's serial.
2. Back up the board: `python3 tools/frl/frl.py backup --board mspm0g3519 --probe <serial>` (needs `frl`, and TI's OpenOCD or DSLite for the chip). It prints the backup folder; keep it ([docs/frl.md](../../docs/frl.md)).
3. Build the image (above).
4. Run it: `FRL_PROBE=<serial> python3 portability/control-loop/run_control.py mspm0g3519 out/control/mspm0g3519/build-O2 out/run/g3519-control`. It needs Python 3, TI Arm Clang's `tiarmnm` (to find the `fom` array in the image), OpenOCD for the MSPM0 boards and DSLite (from CCStudio or UniFlash) for the G3519, G5187 and MSPM33C321A. Each of its three runs loads the image, waits 25 seconds, reads `fom` and prints one line, for example `R,control,mspm0g3519,build-O2,highest_khz=4.29,first_fail_khz=4.29,trials=19,confirm=2/2,cpu_hz=80000000,timer_hz=80000000`. The report words go to `out/run/g3519-control.run<k>.txt`.
5. Compare `highest_khz` with the table. A value within about 2 percent of the median is the same measurement; the spread among the stored runs is 1.3 percent at most (the CC2755P10, 90.06 to 91.25). If `confirm` is not `2/2`, or no line appears, the sweep did not finish: run again with a longer wait, the fifth argument in seconds.
6. Put your program back: `python3 tools/frl/frl.py restore "<backup folder>" --probe <serial>`.

The LP-CC1354P10-1 is not run by this script. Three boards have a run path that was written on 2026-12-20. All three ran that day:

- **LAUNCHXL-F2800137:** `FRL_PROBE=<serial> python3 portability/control-loop/run_control.py f2800137 out/control/f2800137/build-flash-sw out/run/f2800137-control`. CCStudio scripting (`portability/c2000-run`, CCStudio 20 or later) loads the image and reads the 48 words. Each run erases the main-flash sectors the image covers and writes the image there. On 2026-12-20 three loads of this image each read a highest rate of 204.78 kHz and a first failing rate of 205.13 kHz, in 78 seconds in all. The table's 209.42 is the stored row `sw-eoc-flash`; the reading is 2.2 percent lower and the cause is not found. The pre-flash check (`tools/preflight_image.py`) raised nothing on the image. The board was backed up first and its main flash restored afterwards, with the read-back equal to the backup. The `tmu` build was not run.
- **LP-EM-CC2755P10 and LP-EM-CC2340R5:** `FRL_PROBE=<serial> python3 portability/control-loop/run_control.py cc2755p10 out/control/cc2755p10/build-O2 out/run/cc2755p10-control`. DSLite erases the flash, writes the image and starts it, three times by default, and the report comes back on the board's serial port. A run takes up to 5 minutes. On the LP-EM-CC2755P10 on 2026-12-20 the three loads of the -O2 image read highest rates of 90.06, 90.40 and 90.23 kHz, with first failing rates of 93.75, 93.20 and 93.93 kHz, in 28 seconds in all. The board was backed up first and restored afterwards with `frl restore`; the read-back matched except one settings sector that the restored program rewrites itself. On the LP-EM-CC2340R5 the same day the three loads of the -O2 image each read a highest rate of 2.48 kHz and a first failing rate of 2.50 kHz, with 20 trials and `confirm=2/2`. The table's 2.42 is the stored -O2 row, whose first failing rate is 2.45; 2.48 and 2.50 are what the stored -Os row says. The image that ran was built at -O2, and the difference from the -O2 row has not been looked into. The board was backed up first and restored afterwards with `frl restore`; the boot configuration read back equal to the backup, and main flash matched except one settings sector that the restored program rewrites itself.

None of the three restores the board: back it up first and put your program back afterwards, as in steps 2 and 6. The logs of the F2800137, CC2755P10 and CC2340R5 runs are not in EVIDENCE.md. `python3 portability/control-loop/run_control.py --check` needs no board and no tools beyond Python 3.

The run script ran on the MSPM33C321A (DSLite memory read), the L1306 (OpenOCD `program`), the G5187, the CC2755P10 and CC2340R5 (DSLite, report on the serial port) and the F2800137 (CCStudio scripting) on 2026-12-20. Its G3519 path loaded an image that day and read no finished sweep (above). On the G5187 the three runs of the -O2 image read highest rates of 4.24, 4.24 and 4.28 kHz, each with a first failing rate of 4.28 kHz and `confirm=2/2`. The stored runs behind the table's 4.28 are 4.24, 4.28 and 4.28, so two of the three new runs are one step lower. The board was backed up first and restored afterwards, with main flash and NONMAIN read back equal to the backup. The log of that run is not in EVIDENCE.md. Its G3507 path is written from the lab's earlier scripts and was checked only by decoding the stored reports.

## What is here

| Path | What |
|---|---|
| `foc.c`, `foc.h` | The FOC step, once, for every board (origin: `c2000-launchpad/bench/ctrl/`, the same bytes as on every other board's bench folder) |
| `mspm0g/main.c` | The program for the G3519, G5187 and G3507 (one file; the MSPM0 benches differ only in an include line and the board's peripherals) |
| `mspm0l1306/main.c` | The L1306 program (one timer, 640 counts a period) |
| `mspm33c321a/main_fom.c`, `ctrl.syscfg` | The MSPM33C321A program and its SysConfig file |
| `c2000/main.c`, `bench_flash.cmd` | The F2800137 program and its flash layout |
| `boards/ctrl_<chip>.syscfg` | The SysConfig file for each MSPM0 board: clock, timer, ADC, event |
| `../fom/fom.h`, `fom_c28.h` | The rate sweep and result layout, shared; the SysTick counter file `../irq-latency/bench_timer.h` and `../coremark/mspm33c321a/m33_timer.h` are the existing copies |
| `build_control.sh` | One build script for the six boards |
| `run_control.py` | `--check` decodes EVIDENCE.md; with a board, runs an image |
| `EVIDENCE.md` | The raw reports |

The hardware-math and fixed-point variants in the MSPM0 `main.c` are compiled out (they need `hwmath.h` and `foc_iq.h`, which are not here).

## What was checked

Built on a MacBook (Apple Silicon, macOS 26.5) and compared byte for byte, 2026-12-19:

- LP-MSPM0G3507, LP-MSPM0L1306 and LP-MSPM0G5187: equal to the stored images, where one was kept (-O2 and -O3 on the first two, -O3 on the third).
- LP-MSPM0G3519 and LP-MSPM33C321A: no image was kept; equal to a fresh build of the lab's own sources.
- LAUNCHXL-F2800137: 10 bytes larger than the stored image. The shared `fom.h` later gained a rule for the CPU-load pass; with the older file the image is equal. The rate sweep did not change.

These build checks touched no board. The CC1354P10 was not built: its program sits in a separate harness that is not in this folder. The CC2755P10 and CC2340R5 were built at -O2 on 2026-12-20; what each build printed is in logs/build-cc2755p10.txt and logs/build-cc2340r5.txt. No stored image exists to compare them with.
