# Room-occupancy neural network on twelve TI boards: times, source, raw reports and scripts

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes; each build prints its size in bytes. Raw reports: [EVIDENCE.md](EVIDENCE.md).

The smallest of four room-occupancy networks (636 parameters, 11,328 multiply-accumulates, MACs) answers in 0.1196 ms on the LP-AM243 (Cortex-R5F, 800 MHz) and in 9.3 to 9.44 ms on the two 32 MHz MSPM0L boards, in plain C. On the LP-AM13E230 the same network on its neural processing unit (NPU) takes 0.1067 ms. The largest network (32.8k parameters, 611k MACs) takes 5.0903 ms on the LP-AM243, 294.47 ms on the LP-MSPM0L2228, and does not fit the LP-MSPM0L1306.

You can build the program for six boards from the files here with no board, check on your computer that all four networks give the stored answers, and read the raw report behind every number. A run script for six boards is here. For those six it has not been run on a board from this copy. Four more boards build through their board folders: the LP-AM13E230 (plain C only), LP-EM-CC2755P10, LP-EM-CC2340R5 and LP-EM-CC35X1. Their run scripts were written on 2026-12-20. All four ran that day at -O3 (plain C on the LP-AM13E230): three loads of each image, one on the LP-EM-CC35X1, all four networks at the table's times, 20 of 20 classes each.

## Which board and which network

- **Time is cycles divided by the clock.** For the smallest network the plain-C cycles are 95,661 to 119,888 on the Cortex-R5F and the four Cortex-M33 boards that have a count, and 298,189 to 337,592 on the Cortex-M0+ boards: roughly 2.5 to 3.5 times fewer. The cause was not measured.
- **The NPU helps most on the three smaller networks.** On the LP-MSPM0G5187 the build from TI's neural network compiler (NNC) for the NPU is 3.8 to 21.6 times faster than the NNC build for the CPU, except for the largest network (2.3 times). The LP-AM13E230 shows the same pattern: 4.7 to 8.8 times, and 2.4 times for the largest.
- **Fit.** The LP-MSPM0L1306 (4 kB of RAM) holds three of the four networks; the LP-MSPM0L2228 holds all four. The largest network does not link on the L1306 (suspected chip limit: its buffers alone need more than 4 kB as generated; reusing buffers between layers was not run).

This page measures time and the size of the program. It measures no power, no price and no accuracy on a board beyond the 20 test windows.

## What the test does

A room-occupancy network reads 32 samples from 4 sensor channels and says how many people are in the room (four classes). The networks were trained on the UCI Room Occupancy Estimation data set (credit and license in [models/NOTICE.txt](models/NOTICE.txt)), and the class is the count of people. Each network is a small 1D convolutional neural network with 8-bit integer weights, written as plain C. A MAC is one multiply added to a running sum.

| Network | Parameters | MACs | Weights and constants | Scratch RAM | Accuracy on the 1,001 test windows (int8; see the FAQ) |
|---|--:|--:|--:|--:|--:|
| `occ_cnn_500` | 636 | 11,328 | 860 B | 1.1 kB | 88.4 percent |
| `occ_cnn_2k` | 1,748 | 33,856 | 2.1 kB | 1.1 kB | 88.5 percent |
| `occ_cnn_8k` | 8,484 | 157,824 | 9.1 kB | 2.1 kB | 90.9 percent |
| `occ_cnn_30k` | 32,836 | 610,560 | 33.6 kB | 4.1 kB | 85.4 percent |

The names are the rough size in parameters. The accuracy figures come from the training run (`models/<name>/result.json`), not from a board.

**Test windows.** Each network has 20 stored windows, 5 for each count of people, with the class and the four output values (logits) that the trained, quantized model gives. A board run passes only when all 20 windows give the right class and the same four logits.

**What is timed.** One call that does both steps: the input step, which turns the 4 by 32 floats into 8-bit integers (quantize), and the network. The time is the fewest cycles over the 20 windows, each window the best of 5 calls. The cost of two back-to-back timer reads (1 to 43 cycles, printed in each report) is part of it on the CC boards, whose reports say it is not subtracted. The slowest window is also kept (the "most" value in each report). A cycle is one tick of the CPU clock.

**NPU and NNC builds.** NNC turns a network into code for the CPU or for the NPU (a block of hardware for convolutions) on the LP-MSPM0G5187 and the LP-AM13E230. Their rows time the network call only on the G5187, and the call with input normalization on the AM13E230. On the G5187, do not compare them with a plain-C row without that difference: on the G5187 the plain-C call is 2.842 ms for the smallest network without the input step and 3.918 ms with it.

## Plain C, four networks, twelve boards

The build is the model's C source at -O3 and the board's harness at -O2 (TI Arm Clang). Compilers: on the MSPM0 boards 4.0.4 for the model and 5.1.1 for the harness; on the LP-AM243 4.0.4; on the LP-AM13E230, LP-MSPM33C321A, LP-EM-CC2755P10 and LP-CC1354P10-1 5.1.1; the LP-EM-CC2340R5 is under Limits; the LP-EM-CC35X1 5.1.1, with one -O flag for harness and models. All times are the fewest of 20 windows, in milliseconds.

| Board | Core | Clock | 500 | 2k | 8k | 30k | Runs | Raw report here | Build here |
|---|---|--:|--:|--:|--:|--:|---|---|---|
| LP-AM243 | Cortex-R5F | 800 MHz | 0.1196 | 0.326 | 1.3686 | 5.0903 | 3 | Yes, 3 | No |
| LP-AM13E230 | Cortex-M33 | 200 MHz | 0.489 | 1.25 | 5.055 | 18.711 | 1 | No | Yes, through `am13e230/bench` |
| LP-EM-CC35X1 | Cortex-M33 | 160 MHz | 0.602 | 1.538 | 6.25 | 24.4 | The row says 2 | No | Yes, through `cc35x1/occ` |
| LP-MSPM33C321A | Cortex-M33 | 160 MHz | 0.749 | 1.856 | 7.377 | 27.209 | 1 | No | Yes |
| LP-EM-CC2755P10 | Cortex-M33 | 96 MHz | 1.011 | 2.600 | 10.543 | 39.035 | 3 | Yes, 3 | Yes, through `cc2755p10/bench` and the recipes in `cc2340r5/bench` |
| LP-CC1354P10-1 | Cortex-M33 | 48 MHz | 2.326 | 6.224 | 25.839 | 96.441 | 3 | Yes, 3 | No |
| LP-MSPM0G3519 | Cortex-M0+ | 80 MHz | 3.91 | 9.04 | 35.27 | 129.39 | 1 | Yes, 1 | Yes |
| LP-MSPM0G5187 | Cortex-M0+ | 80 MHz | 3.918 | 9.048 | 35.273 | 129.400 | 1 | Yes, 1 | Yes |
| LP-MSPM0G3507 | Cortex-M0+ | 80 MHz | 4.0 | 9.05 | 35.27 | 129.4 | 1 | Yes, 1 block | Yes |
| LP-EM-CC2340R5 | Cortex-M0+ | 48 MHz | 7.033 | 16.588 | 63.161 | 228.854 | 3 | Yes, 3 | Yes, through `cc2340r5/bench` |
| LP-MSPM0L1306 | Cortex-M0+ | 32 MHz | 9.3 | 21.9 | 83.7 | does not fit (see Fit) | 1 | Yes, 1 | Yes |
| LP-MSPM0L2228 | Cortex-M0+ | 32 MHz | 9.44 | 21.43 | 81.60 | 294.47 | 1 | Yes, 1 | Yes |

Every value equals its row in `data/results/<board>.csv` (test `ai_occ_latency`, variant `occ_cnn_<size>-c-o3`). Where a report is here, `python3 portability/ai-inference/run_occ.py --check` decodes it again and finds every value equal to its row (51 values).

The whole call for the smallest network, in cycles, from the same reports: 95,661 (LP-AM243), 97,076 (CC2755P10), 111,631 (CC1354P10), 298,189 (L1306), 302,222 (L2228), 312,923 (G3519), 313,438 (G5187), 320,386 (G3507), 337,592 (CC2340R5). The rows give 97,821 (AM13E230) and 119,888 (MSPM33C321A). The CC35X1 has no cycle count: its cycle counter reads 0 (tag: chip limit as shipped; it still read 0 with `DEMCR.TRCENA` set), so the row is a mean over a loop of at least 100 ms timed by the 1 ms RTOS tick, and time multiplied by the clock is not a cycle count.

**The input step is a large part of the smallest network on Cortex-M0+.** The fewest quantize cycles over the 20 windows are 96,033 on the G3507 (whole call 320,386) and 103,366 on the CC2340R5 (337,592), against 5,430 on the CC2755P10 and 6,263 on the LP-AM243. Floating-point work in software on a core with no floating-point unit is the suspected cause (tag: unknown, suspected chip limit); it was not isolated.

## The NPU on two boards

Three runs each, identical to the cycle on the G5187 and, on the AM13E230 (NNC 2.1.2), identical except the smallest network on its NPU, which differs by up to 11 cycles. All runs give 20 of 20 windows right. Times in milliseconds, fewest of 20 windows.

| Board | Build | 500 | 2k | 8k | 30k |
|---|---|--:|--:|--:|--:|
| LP-MSPM0G5187, 80 MHz | NNC for the CPU | 4.938 | 11.978 | 45.644 | 159.219 |
| LP-MSPM0G5187, 80 MHz | NNC for the NPU | 1.292 | 1.451 | 2.116 | 69.396 |
| LP-AM13E230, 200 MHz | NNC for the CPU | 0.4992 | 1.3763 | 5.5441 | 22.9091 |
| LP-AM13E230, 200 MHz | NNC for the NPU | 0.1067 | 0.2051 | 0.6297 | 9.5348 |

For the largest network NNC kept one convolution on the CPU, because its weights could overflow the NPU's 18-bit accumulator (the compile log is in EVIDENCE.md). That is the suspected reason the largest network gains least. The other three networks are fully offloaded: the logs list their convolutions as offloaded and carry no warning.

The LP-EM-CC2340R5 has NNC rows for the CPU build in `data/results/cc2340r5.csv`; no report for them is in this folder.

## Limits

- **One library per core type, one input.** The same 20 windows ran everywhere. The slowest window is at most 2.9 percent slower than the fastest on every board that has a report here (the CC2340R5, smallest network, is the largest gap), so other input would move the numbers little.
- **Time is not clock-normalized.** The table lists time at each board's own clock. The cycles column removes the clock, not the flash wait states (flash reads that take extra clock cycles) or the cache: the AM13E230 ran with 3 wait states, the MSPM33C321A with 2, the CC2340R5 with 2.
- **Best of 5, best of 20.** Both choices hide a cold cache and a slow window. A first call in a real program can be slower.
- **Three plain-C boards without a report here.** The AM13E230 row's log is not in this copy; `run_occ.py --check` decodes it when the log is present and skips it otherwise. The MSPM33C321A row names a log that is not in this repository, and the CC35X1 has no kept report, so the CC35X1 decoding is checked only against the program's print format. Their values are stored rows only.
- **Two original reports are not in this repository.** The LP-MSPM0G3507 and LP-MSPM0L2228 result words were copied into EVIDENCE.md from files kept outside it.
- **The LP-EM-CC2340R5 compiler.** Its row says TI Arm Clang 5.1.1; its report says the model archives are 4.0.4 and the harness is 5.1.1.
- **The LP-AM243 clock is nominal.** The times use 800 MHz; its report says 799.98.
- **Not rebuildable from this folder.** The LP-AM243 and LP-CC1354P10-1 programs sit in SDK harnesses that are not shipped. The LP-AM13E230 (plain C), LP-EM-CC2340R5, LP-EM-CC2755P10 and LP-EM-CC35X1 programs build through their board folders, not from this folder alone. The CC2340R5's NNC rows cannot be rebuilt: the prebuilt model archive they link is not kept. No NPU or NNC image can be rebuilt: the NNC compiler and its runtime are TI's and are not shipped.

## Build it

Run each command from the root of this repository. The build finds TI's tools the way [docs/frl.md](../../docs/frl.md) describes (TI's install folders, or `FRL_MSPM0_SDK`, `FRL_MSPM33_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG`). Output goes to `./out/occ/<board>/<model>/` (set `OCC_OUT` to move it).

| Board | Tools it needs |
|---|---|
| LP-MSPM0G3507, G3519, G5187, L1306, L2228 | TI Arm Clang 5.1.1.LTS and 4.0.4.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.27.0 or newer |
| LP-MSPM33C321A | TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0 |
| LP-AM13E230, plain C | TI Arm Clang 5.1.1.LTS, AM13E2x SDK 26.01.00.03, SysConfig 1.28.0 |
| LP-EM-CC2755P10, LP-EM-CC2340R5 | TI Arm Clang 5.1.1.LTS (and 4.0.4.LTS for the CC2340R5's models), F3 SDK 9.21.00.36, SysConfig (the rows name 1.26.3; 1.28.1 was used here) |
| LP-EM-CC35X1 | TI Arm Clang 5.1.1.LTS, Wi-Fi SDK 10.20.00.39, Wi-Fi Toolbox 4.3.23, SysConfig 1.28.0 |
| Host check | `clang` or `cc` only |

```bash
portability/ai-inference/build_occ.sh mspm0g3519 occ_cnn_500      # one image per network; 500 was built here
portability/ai-inference/build_occ.sh mspm0g3507                  # one image with all four networks
portability/ai-inference/build_occ.sh mspm33c321a occ_cnn_500
portability/ai-inference/build_occ.sh am13e230 occ_cnn_500     # plain C, -O3 and -Os; output in ./out/am13e230
portability/ai-inference/build_occ.sh cc2755p10 O3               # also cc2340r5, cc35x1: the argument is the level; one image, all four networks
portability/ai-inference/host_check.sh                            # no board: all four networks on your computer
```

Each build prints the flash and RAM the image uses, in bytes (RAM counts the reserved stack), and the first 16 hex digits of the SHA-256 of `occupancy.bin`. `OCC_COMPARE=<an earlier occupancy.out>` also says whether the bytes are equal. `host_check.sh` compiles the four plain-C networks with a stand-in harness and prints one line each; it needs no TI tool and gives no cycle counts.

| Board | 500 | 2k | 8k | 30k |
|---|--:|--:|--:|--:|
| LP-MSPM0L1306 | 18.3 kB, RAM 2.2 kB | 21.6 kB, RAM 2.2 kB | 28.6 kB, RAM 3.2 kB | does not link |
| LP-MSPM0L2228 | 18.4 kB, RAM 3.2 kB | 21.6 kB, RAM 3.2 kB | 28.7 kB, RAM 4.2 kB | 52.8 kB, RAM 6.2 kB |
| LP-MSPM0G5187 | 20.0 kB, RAM 3.4 kB | 23.2 kB, RAM 3.4 kB | 30.3 kB, RAM 4.4 kB | 54.4 kB, RAM 6.4 kB |
| LP-MSPM0G3519 | 20.3 kB, RAM 3.4 kB | not built here | not built here | not built here |
| LP-MSPM0G3507, all four in one image | 118.9 kB, RAM 12.8 kB | | | |
| LP-MSPM33C321A | 20.3 kB, RAM 9.2 kB | not built here | not built here | not built here |

Sizes are of the linked image, which holds the test windows, the harness and start-up code as well as the network. The largest network on the L1306 stops with `program will not fit into available memory` (tag: unknown, suspected chip limit, as under Fit).

## Run it on a board you own

Running replaces the program on the board. Back it up first, and put it back afterwards.

1. Find your probe: `python3 tools/frl/frl.py detect` (needs Python 3 and the board plugged in). It prints the probe's serial.
2. Back up the board: `python3 tools/frl/frl.py backup --board mspm0g3519 --probe <serial>`. Keep the backup folder it prints ([docs/frl.md](../../docs/frl.md)).
3. Build the image (above).
4. Run it: `FRL_PROBE=<serial> python3 portability/ai-inference/run_occ.py mspm0g3519 out/occ/mspm0g3519/occ_cnn_500 out/run/g3519-occ 3 30`. The last two arguments are the number of runs and the wait in seconds. It exits at once if `FRL_PROBE` is not set. Each run loads the image, waits 30 seconds, reads the result block from RAM and prints one line per network, for example `R,occ,<board>,<image>,<model>_cycles=<n>,<model>_ms=<ms>,cpu_hz=<hz>,class_ok=20/20,bad=0`. The words go to `out/run/g3519-occ.run<k>.txt`. The wait must cover 20 windows times 16 calls: about 1.5 seconds for the smallest network on an 80 MHz board and 41 seconds for the largest (pass 60). On the 32 MHz LP-MSPM0L2228 the largest takes 94 seconds (pass 120).
5. Compare the cycles with the cycles list under the plain-C table. If no line appears, the program most likely did not finish: run again with a longer wait (the last argument).
6. Put your program back: `python3 tools/frl/frl.py restore "<backup folder>" --probe <serial>`.

`python3 portability/ai-inference/run_occ.py --check` needs no board and no tools beyond Python 3. For those six boards the run script has not been run on a board: its board mode was tested with stand-ins for the tools, and its decoding with `--check` on the stored reports.

Four boards have a run path that was written on 2026-12-20. All four ran that day (results under the table). Each takes the board and its build folder the way step 4 does:

| Board | Build folder | What a run does to the board |
|---|---|---|
| LP-AM13E230 | `out/am13e230/occ-occ_cnn_500-O3` | The first run erases and writes the main-flash sectors the image covers; later runs only reset the board and read the result from RAM |
| LP-EM-CC2755P10, LP-EM-CC2340R5 | `out/occ/cc2755p10/c-O3` | DSLite erases the flash, writes the image and starts it, three times by default; the report comes back on the board's serial port |
| LP-EM-CC35X1 | `out/occ/cc35x1/occ/O3` | TI's Wi-Fi Toolbox writes the signed image into the board's flash and the board is reset. The image does not start the radio. This board's flash cannot be read back, so no backup can be taken and nothing can put the old program back: keep your own signed image to reload. Until 2026-12-20 the image check (`tools/preflight_image.py`) refused this image, because it read the vector table at the wrong address for this board's flash layout. The check is fixed and passes the image, and the script no longer stops there |

Except on the CC35X1, back the board up first and put your program back afterwards (steps 2 and 6): none of these restores it.

On the LP-EM-CC2755P10 on 2026-12-20 the -O3 image was loaded three times. Every load read 1.011 ms for `occ_cnn_500`, 2.600 for `occ_cnn_2k`, 10.543 for `occ_cnn_8k` and 39.035 for `occ_cnn_30k`, each with 20 of 20 classes right. Those are the table's values. The three loads took 65 seconds in all. The board was backed up first and restored afterwards with `frl restore`; the read-back matched except one settings sector that the restored program rewrites itself. The log of this run is not in EVIDENCE.md.

On the LP-EM-CC2340R5 on 2026-12-20 the -O3 image was loaded three times. Every load read 7.0332 ms for `occ_cnn_500`, 16.5883 for `occ_cnn_2k`, 63.1614 for `occ_cnn_8k` and 228.8544 for `occ_cnn_30k`, each with 20 of 20 classes right. Those equal the table's 7.033, 16.588, 63.161 and 228.854. The board was backed up first and restored afterwards with `frl restore`; the boot configuration read back equal to the backup, and main flash matched except one settings sector that the restored program rewrites itself. The log of this run is not in EVIDENCE.md.

On the LP-EM-CC35X1 on 2026-12-20 the -O3 image ran once. It read 0.602 ms for `occ_cnn_500`, 1.538 for `occ_cnn_2k`, 6.250 for `occ_cnn_8k` and 24.400 for `occ_cnn_30k`, each with 20 of 20 classes right. Those are the table's values. The -Os image was not run. The first try stopped with "no .../toolbox/tool_settings.json": `cc35x1/occ/build.sh` linked the program and left out the Toolbox step that makes the signed image. The step is now in the build script, and both levels build with it. Before the run the board held another program. Afterwards that program's saved signed bundle was programmed back with the Toolbox, and the console printed its start-up lines again. The board cannot be read back, so that is a reprogram from the saved bundle seen starting, not a byte-for-byte comparison. No erase of the whole flash was run. The log of this run is not in EVIDENCE.md.

On the LP-AM13E230 on 2026-12-20 the four plain-C images built at -O3 were each run three times. Every run read 0.4891 ms for `occ_cnn_500`, 1.2504 for `occ_cnn_2k`, 5.0554 for `occ_cnn_8k` and 18.7109 for `occ_cnn_30k`, each with 20 of 20 classes right. Those equal the table's 0.489, 1.25, 5.055 and 18.711. The -Os images and the NPU and NNC images were not run. The pre-flash check (`tools/preflight_image.py`) raised nothing on any of the four images. The board was backed up first and restored afterwards, with the main-flash read-back equal to the backup. The logs of these runs are not in EVIDENCE.md.

## What is here

| Path | What |
|---|---|
| `models/<name>/` | The four networks as C source, their 20 test windows, `layers.json` and `result.json`; `models/NOTICE.txt` holds the data credit |
| `mspm0/occ_one.c`, `occ_all.c` | The MSPM0 timing programs: one network per image, or all four |
| `m33/occ_m33.c` | The MSPM33C321A timing program, with the DWT cycle counter |
| `host_main.c`, `host_check.sh` | The computer-side check of class and logits |
| `build_occ.sh` | One build script for six boards |
| `run_occ.py` | `--check` decodes EVIDENCE.md; with a board, runs an image |
| `EVIDENCE.md` | The raw reports |

The timer header (`bench_timer.h`) comes from [portability/irq-latency](../irq-latency/README.md) and the MSPM33C321A start-up files from [portability/coremark](../coremark/README.md). 

## What was checked

Built on macOS 26.5 (Apple Silicon), 2026-12-20, from a copy holding only the shipped files; no board was used. "Equal" means the image bytes match a stored image.

| Image | Compared with | Result |
|---|---|---|
| LP-MSPM0L1306, 500, 2k and 8k | the stored images that gave the numbers | equal |
| LP-MSPM0G3507, all four networks | the stored image that gave the numbers | equal |
| LP-MSPM0L2228, LP-MSPM0G5187, LP-MSPM0G3519 (500 only), LP-MSPM33C321A (500 only) | no stored image compared | built; sizes only |

The host check passes 4 of 4 networks: 20 of 20 classes, 20 of 20 logits, and the split call (`run_q`) equal to the whole call on every window. `run_occ.py --check` finds all 51 decoded values equal to their rows. The LP-AM243 and LP-CC1354P10-1 were not built. The AM13E230 plain-C images (`occ_cnn_500`, -O3 and -Os) and the CC2755P10, CC2340R5 and CC35X1 images at -O3 were built on 2026-12-20; what each build printed is in `logs/build-<board>.txt`, for example logs/build-cc2755p10.txt. The CC2755P10 build's flash and RAM (136.9 kB and 18.1 kB) are the same byte counts as the `ai_occ_c`, O3 line of `cc2755p10/bench/out/images.csv`. The CC2340R5 build's (134.4 kB and 17.9 kB) are the same as the `ai_occ_c`, O3 row in `cc2340r5/bench/README.md`. The AM13E230 and CC35X1 have no stored size to compare.

FAQ entries for the problems named here: [LP-MSPM0L1306](../../mspm0l1306/FAQ.md) (fit), [LP-MSPM0G5187](../../mspm0g5187/FAQ.md) (NPU gain, input-step cost, test windows, run script), [LP-AM13E230](../../am13e230/FAQ.md) (NNC gain) and [LP-EM-CC35X1](../../cc35x1/FAQ.md) (cycle counter).

Next: build and run the smallest network on a board you own (Build it, then Run it), or compare the same boards on the FFT page ([portability/fft](../fft/README.md)).
