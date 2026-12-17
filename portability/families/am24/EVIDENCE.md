# AM24x (LP-AM243): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `am243x`.

Counts: 10 ports, 0 cross-chip tests, 14 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| Apache NuttX 13.1.1 on the LP-AM243 | Works | am243x | Apache NuttX 13.1.1 reaches the NuttShell prompt on one Cortex-R5F core of the LP-AM243, 0.20 s after the RAM load, and upstream's ostest runs 30 test sections and exits with status 0 in each of 3 runs (14 of 14 host checks each time). NuttX had no AM64x or AM243x support; the port adapts its AM67 layer. Load size `216,228 bytes`; a thread switch takes 330.8 cycles (0.413 us) yielding and 422.2 cycles (0.528 us) through a semaphore, against 202.5 and 360.1 for ThreadX on the same core. | [`ports/nuttx-am243/README.md`](../../../ports/nuttx-am243/README.md) | [am243x](../../../data/results/am243x.csv) 8 |
| Audio DSP and codec blocks on one Cortex-R5F of the LP-AM243 | Works | am243x | Opus, SpeexDSP, libebur128, RNNoise, CMSIS-DSP biquads, FIRs and FFTs, and own channel mixes, limiter gain law, compressor, delay line, crossover, long FIR convolution and NLMS echo canceller ran on one Cortex-R5F core at 800 MHz, each block alone with its output checked against a reference: a host reference for the filter, FFT, codec, resampler, echo canceller, noise suppression, loudness and crossover blocks, and a plain reference in the same image for the mixes, gain law, compressor, delay, convolution and NLMS blocks; the largest is RNNoise with int8 weights at 69.1 percent of one core, every other block is 42.2 percent or less. | [`ports/audio-dsp-r5f/README.md`](../../../ports/audio-dsp-r5f/README.md) | [am243x](../../../data/results/am243x.csv) 40 |
| Eclipse ThreadX 6.5.2 on the LP-AM243 | Works | am243x | Eclipse ThreadX 6.5.2, unmodified, runs on one Cortex-R5F core of the LP-AM243: upstream's eight-thread sample passes 26 of 26 host checks in each of 3 runs, including an exact queue check on 3,000,000 snapshots; a thread switch takes 202.5 cycles (0.253 us), interrupt to thread has a median of 1.69 us; 92.5 kB of load size. With the same flags and timing, FreeRTOS's semaphore switch is 5.5 times slower with TI's configuration and 2.3 times slower with its latency option on. | [`ports/threadx-am243/README.md`](../../../ports/threadx-am243/README.md) | [am243x](../../../data/results/am243x.csv) 14 |
| Mongoose 7.24 device dashboard, REST and MQTT on the LP-AM243 | Works | am243x | Mongoose 7.24, unmodified, serves a device dashboard, a REST endpoint with live board values and a 1 MiB download from the LP-AM243's R5F over the SDK's lwIP sockets, and publishes to a Mosquitto broker twice a second: 20 of 20 host checks pass in each of 3 fresh RAM loads, the first HTTP reply comes 13.5 s after the load (median) (the DHCP address), and a 1 MiB download runs at 9.9 MB/s. | [`ports/mongoose-am243/README.md`](../../../ports/mongoose-am243/README.md) | [am243x](../../../data/results/am243x.csv) 10 |
| Post-quantum key exchange and signatures on seven boards: LP-CC1354P10-1, LP-EM-CC2340R5, LP-AM243, LP-MSPM0G3519, LP-MSPM33C321A, LP-EM-CC2755P10 and LP-MSPM0G5187 | Works | am243x | ML-KEM-768 key exchange passes NIST's known-answer vectors on seven boards and ML-DSA-44 signatures on six, from a 36 kB Cortex-M0+ to an 800 MHz Cortex-R5F; the LP-CC1354P10-1 also agrees a key with a Mac. | [`cc1354p10/pqc-join/README.md`](../../../cc1354p10/pqc-join/README.md) | _am243x none_ |
| RunCPM (CP/M 2.2 and a Z80) on the LP-AM243 | Works | am243x | RunCPM, unchanged, boots a CP/M 2.2 prompt in 2.2 s on one Cortex-R5F core of the LP-AM243 with a 640 kB RAM disk; its Z80 passes all 67 ZEXDOC groups in each of 3 runs in 331 s (46.7 billion T-states, 141 MHz of Z80, 35 times a 4 MHz Z80); 147.6 kB image, 782.6 kB RAM; flash not written. | [`ports/runcpm/README.md`](../../../ports/runcpm/README.md) | [am243x](../../../data/results/am243x.csv) 8 |
| Sensor-fusion cost per update (Fusion library) on the LP-MSPM0G3507 and LP-MSPM33C321A | Works | am243x | One 9-axis update of the Fusion attitude library takes 19.8k cycles (248 microseconds at 80 MHz) on the LP-MSPM0G3507, which has no FPU, and 432 cycles (2.7 microseconds at 160 MHz) on the LP-MSPM33C321A, which has one: the same in 3 of 3 runs on each board. The library compiles unmodified for both, and for the C28x and Cortex-R5F, where the images were only linked. | [`ports/sensor-fusion-bench/README.md`](../../../ports/sensor-fusion-bench/README.md) | [am243x](../../../data/results/am243x.csv) 8 |
| SQLite 3.54.1 on the LP-AM243 | Works | am243x | SQLite 3.54.1, unmodified, runs bare metal on one Cortex-R5F core of the LP-AM243 with an in-memory database and a SQL prompt on the serial port: 525 kB image, 672 kB heap, 10,000 inserts in 95 ms (105,800 a second), 55 of 55 statements equal the Mac's sqlite3 in each of 3 runs, and an out-of-memory statement returns an error with the prompt still alive. | [`ports/sqlite/README.md`](../../../ports/sqlite/README.md) | [am243x](../../../data/results/am243x.csv) 14 |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | am243x | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | [`ports/ulisp/README.md`](../../../ports/ulisp/README.md) | _am243x none_ |
| WAMR 2.4.6 (WebAssembly Micro Runtime) on the LP-AM243 | Works | am243x | WAMR 2.4.6, unmodified, runs WebAssembly bare metal on one Cortex-R5F core of the LP-AM243 in a classic and a fast interpreter build (135.4 kB and 142.1 kB images, 640 kB pool): fib(20) takes 11.9 ms classic and 8.6 ms fast against 0.25 ms in C on the same core (47 and 34 times), 98 of 98 checks against the same .wasm in node pass in each of 3 runs per interpreter, including 17 traps with the prompt still alive and a 6,400 kB module refused cleanly. | [`ports/wamr/README.md`](../../../ports/wamr/README.md) | [am243x](../../../data/results/am243x.csv) 54 |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| _none on record_ | | | | | | | | | | |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Works | TI Arm Clang 4.0.4.LTS: 163 of 194 SDK examples built, 82 of 121 first-core projects printed a pass; CoreMark 2,931 per core | [`site/benchmarks.html`](../../../site/benchmarks.html) |
| Compilers | GCC | Works | Zephyr SDK's GCC 14.3 built and ran hello_world and blinky on the first R5F core | [`data/results/am243x.csv`](../../../data/results/am243x.csv) |
| Ways to build and flash | Terminal, no IDE | Works | SDK makefiles and a RAM load from the terminal; blink 31 s, 15 examples built by prebuild.sh | [`site/board-am243x.html`](../../../site/board-am243x.html) |
| Operating systems | FreeRTOS | Works | TI's FreeRTOS IPC example ran: 3.19 us round trip with four partner cores | [`data/results/am243x.csv`](../../../data/results/am243x.csv) |
| Operating systems | Zephyr | Works | Upstream lp_am243/am2434/r5f0_0 hello_world and blinky run from RAM; the M4 blinky does not build | [`data/results/am243x.csv`](../../../data/results/am243x.csv) |
| Operating systems | Linux | Not for this chip | Microcontroller; no Linux port |  |
| Maker platforms | ESPHome | Not for this chip | No ESPHome platform; the platforms cover only CC23xx, CC27xx and CC35xx | [`ports/esphome-ti/README.md`](../../../ports/esphome-ti/README.md) |
| Maker platforms | Arduino | Not for this chip | No core found 17 Oct 2026; only Energia-era TI cores exist (MSP430, MSP432, Tiva) | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | PlatformIO | Not for this chip | None in the registry 17 Oct 2026; its only TI platform is MSP430 | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | Rust (embassy) | Not for this chip | No crate found 17 Oct 2026; embassy-mspm0 covers MSPM0 only | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Code from other ecosystems | Nordic BLE apps | Not for this chip | No radio on the chip |  |
| Code from other ecosystems | Wi-Fi provisioning over BLE | Not for this chip | No radio on the chip |  |
| Smart home | Matter | Not for this chip | No radio on the chip |  |
| Smart home | Thread | Not for this chip | No radio on the chip |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [am243x](../../../data/results/am243x.csv) | 301 | measured 278, not_supported 7, not_run 7, waiting 5, failed 4 |
