# Sound level meter: a PDM microphone stream to A-weighted dB on the LP-MSPM0G3519, LP-MSPM0G5187, LP-MSPM33C321A and LP-AM13E230

> **Not in this repository:** `bench/run.py`, `portability/sound-level/bench/build.sh`. The steps on this page that use them will not run from a clone.

One C file turns a 1-bit PDM stream at 2.304 MHz into an A-weighted sound level in 0.1 dB steps, once every 125 ms. The integer build ran the same stored test stream on the LP-MSPM0G3519, LP-MSPM0G5187, LP-MSPM33C321A and LP-AM13E230 and read 100.0 dB(A) on all four, the value the Mac build reads. On a Cortex-M0+ at 80 MHz it takes 45 % of the CPU. That input was a stored synthetic stream, not a microphone, and nothing here was checked against a calibrated sound source or measured for current.

Terms: [vocab](../../docs/vocab.md). PDM is pulse-density modulation, the 1-bit stream a digital MEMS microphone outputs. dB(A) is a level weighted to how the ear responds. dBFS is decibels below the largest value the chain can hold. 1 kB = 1,024 bytes. Write-up: [the experiment page](../../docs/experiments/2026-12-08-sound-level-meter-four-boards.md).

## What is proven and what is not

| Question | Answer | Evidence |
|---|---|---|
| Does the integer chain give the same level on four chips? | Yes, for one stored stream: 100.0 dB(A) in every run on all four boards | `results/results.csv`, rows in `data/results/<board>.csv` |
| Does it keep up in real time on a Cortex-M0+? | Yes at 80 MHz (45.3 % of the CPU, worst 1 ms block 52.6 % of 1 ms), no at 32 MHz (103.2 %) | same |
| Is the weighting right? | Within 0.15 dB of the analog A curve from 20 Hz to 12.5 kHz in a Mac test with synthetic tones | `test/host_results.json`, rerun here 2026-12-08 |
| Does a live PDM stream arrive intact? | A looped-back SPI stream: 2,000 of 2,000 blocks equal, no overflow. No microphone was wired | `results/results-live.csv` |
| Is it accurate against real sound? | Not tested: no calibrated source, no reference meter | not run |
| What does it cost in current? | Not measured: no current meter was used | not run |

The 100.0 dB(A) input: `bench/pdm_1k.h` holds 20 ms of PDM made on a Mac by `test/ns_host tone 1000 0.1 0.02`, a 1 kHz sine at 0.1 of full scale (-20 dBFS) run through a 2nd-order sigma-delta modulator. The bench program replays it from flash, 50 times per second of audio, in 1 ms blocks. With the calibration constant 120 dB the expected reading is -20 + 120 = 100.0 dB(A) (A-weighting is 0 dB at 1 kHz), and the Mac build prints the same. Rebuilding the vector here with that command reproduces the committed file byte for byte. Because the input is the stored vector, 100.0 dB(A) says the chain computes the same thing on each chip. It does not say a sound at 100 dB SPL reads 100.0.

## The chain

1. **PDM to 96 kHz.** An order-4 CIC filter with decimation 24, run as a 96-tap FIR on twelve 256-entry byte tables, so 12 table lookups per output sample. Worst alias gain -48.8 dB (`design/response.json`).
2. **96 kHz to 48 kHz.** A 33-tap least-squares FIR that also undoes the CIC droop and the bilinear-transform error of the weighting filter up to 16 kHz. Stopband -48.2 dB.
3. **A-weighting at 48 kHz.** A bilinear transform of the analog prototype. The float build uses three biquads. The fixed build uses the same filter as four first-order high-pass and two first-order low-pass sections with 16-bit coefficients, so a core without a 64-bit multiply needs only its 32-bit multiply.
4. **Level.** Mean square over 6 k samples (125 ms), one `log10f` per window, result in 0.1 dB steps. `NS_CAL_DB` (120) is the offset from dB re full scale to dB SPL. It fits a microphone with sensitivity -26 dBFS at 94 dB SPL, which is an assumption about the microphone, not a measured value.

Build one arithmetic variant with `-DNS_FIXED` (integer only) or `-DNS_FLOAT` (single-precision float after step 1, for cores with an FPU). Feed whole multiples of 3 bytes; the level does not depend on how the stream is cut into calls.

## Results

Rows are in `data/results/mspm0g3519.csv`, `mspm0g5187.csv`, `mspm33c321a.csv` and `am13e230.csv`, tests `sound_level_*`. CPU share is the whole chain for 1 s of audio fed in 1 ms blocks, TI Arm Clang 5.1.1.LTS -O2, code in flash, cycle counter. Source: `results/results.csv`.

| Board | Core and clock | Fixed | Float | Reading |
|---|---|--:|--:|---|
| LP-MSPM0G3519 | Cortex-M0+, 80 MHz | 45.3 % | not run | 100.0 dB(A) |
| LP-MSPM0G3519 | Cortex-M0+, 32 MHz | 103.2 %, does not keep up | | 100.0 dB(A) |
| LP-MSPM0G5187 | Cortex-M0+, 80 MHz | 45.3 % | not run | 100.0 dB(A) |
| LP-MSPM33C321A | Cortex-M33, 160 MHz | 13.9 % | 19.7 % | 100.0 dB(A) |
| LP-MSPM33C321A | Cortex-M33, 32 MHz | 53.8 % | 85.0 % | 100.0 dB(A) |
| LP-AM13E230 | Cortex-M33, 200 MHz | 8.9 % | 13.9 % | 100.0 dB(A) |
| LP-AM13E230 | Cortex-M33, 100 MHz | 17.2 to 17.3 % | 27.4 % | 100.0 dB(A) |
| LP-AM13E230 | Cortex-M33, 32 MHz | 53.6 % | 84.9 % | 100.0 dB(A) |

- On the G3519 the optimisation level moves the load: -O2 45.3 %, -O3 46.4 %, -Os 57.2 %, all at 80 MHz.
- One to three runs per row, so no row is a three-run median. The AM13E230 is prototype silicon. The G3519 -O2 and the G5187 -O2 images run the same source on the same core and clock and read 45.26 % and 45.25 %.
- Image size (rebuilt here 2026-12-08, `results/build-log-2026-12-08.txt`): the fixed -O2 image is 15.3 kB of flash and 17.4 kB of RAM on the G3519, 15.2 kB and 17.4 kB on the G5187. The flash figure includes the 5.8 kB test vector and the RAM figure a 4 kB stack; 12.4 kB of RAM is the filter state, of which 12 kB is the byte table built at start. The M33 images are 15.9 kB and 17.2 kB, the AM13E230 image 20.5 kB and 22.2 kB, with that board's own startup and driver libraries.
- Live capture on the G3519 (`bench/live.c`): SPI1 as controller with internal loopback clocks the stored vector out by DMA and a second DMA channel receives it into a ring in RAM while the chain runs. 2,000 blocks, 0 differ, 0 overflow, chain 45.1 % of the CPU at an SPI rate of 2.353 Mbit/s. An earlier run with clock phase 0 paused the clock 1.5 bit times after every byte (1.982 Mbit/s), which a PDM microphone cannot take; it is kept for that finding. 2.353 MHz is 2.1 % above 2.304 MHz; an exact clock needs a PLL setting that was not set up. A scope on the clock line has not confirmed the continuous clock. This proves the SPI, the DMA and the real-time budget, not a microphone's timing or noise.
- The first version used biquads with 64-bit sums and took 174 % of the 80 MHz M0+ for the whole chain, 96 % of it in the A-weighting alone (`results/results-first-version-64bit.csv`; that version also had a slower FIR). The first-order form does the weighting in 9.8 %.

## Layout

| Path | What it is |
|---|---|
| `core/ns.c`, `ns.h`, `ns_coefs.h` | The chain, the same source on every board. `ns_coefs.h` is written by `design/design.py` |
| `design/design.py` | Designs the filters (numpy only), writes `core/ns_coefs.h` and `design/response.json` |
| `test/ns_host.c`, `run_host.py` | Host harness and the check; `host_results.json` is its output |
| `bench/main.c` | Timing image: each stage timed alone, then the whole chain per 1 ms block |
| `bench/live.c` | SPI loopback capture on the G3519 |
| `bench/mic.c` | Onboard microphone path on the G5187 (I2S, PCM output, so only the weighting and level stages run) |
| `bench/pdm_1k.h`, `.bin` | The stored test vector |
| `bench/build.sh`, `run.py`, `run_live.py`, `read_mic.py` | Build and read-back scripts |
| `boards/<board>/` | What each board changes: its clock and SysConfig choice, and the SysConfig file where TI's example was not enough |
| `results/` | Logs the rows cite: timing and live CSVs, linker maps, the build log |

## Boards

| Board | Core | Where its configuration comes from | Files here |
|---|---|---|---|
| LP-MSPM0G3519 | Cortex-M0+, 80 MHz from the PLL | SysConfig of the SDK's `sysctl_mclk_syspll` example (32 MHz: `gpio_toggle_output`) | none; `bench/live.c` sets up SPI1 and DMA in code |
| LP-MSPM0G5187 | Cortex-M0+, 80 MHz | the same SDK example | `boards/mspm0g5187/mic.syscfg` for the onboard microphone image |
| LP-MSPM33C321A | Cortex-M33 with FPU, 32 or 160 MHz | the SDK's `empty` (32 MHz) and `sysctl_mclk_syspll` examples | none |
| LP-AM13E230 | Cortex-M33 with FPU, 32, 100 or 200 MHz | the SDK's CoreMark example, clock set in `bench/main.c` | none |

## Run it

On a Mac, no board needed. Needs a C compiler and numpy.

```bash
python3 portability/sound-level/design/design.py      # coefficients, designed response
python3 portability/sound-level/test/run_host.py      # host check, float and fixed builds; ends with PASS
```

Result of the second command on 2026-12-08: PASS. Both builds: worst error 0.15 dB at 20 Hz up to 12.5 kHz, -0.30 dB at 16 kHz, -10.68 dB at 20 kHz; at 1 kHz the level error is 0.0 dB from -6 to -60 dBFS, 0.2 dB at -70 and 2.1 dB at -80 (the source's own noise); calls of 3, 9, 288 and 3 k bytes give the same level; a 100 Hz tone reads 19.2 dB below the 1 kHz tone, so a chain with the weighting bypassed fails. The test source is a 2nd-order sigma-delta modulator, and a real microphone is 4th order. The class 1 limits in the script were written from memory, not from the standard, so this is not a conformance claim.

Build the board images (needs TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0 and the SDK for the board, under `/Applications/ti`):

```bash
portability/sound-level/bench/build.sh g3519 FIXED O2          # also g5187, m33, am13; optional clock in MHz
MAIN=live portability/sound-level/bench/build.sh g3519 FIXED O2
MAIN=mic SYSCFG_FILE=$PWD/portability/sound-level/boards/mspm0g5187/mic.syscfg portability/sound-level/bench/build.sh g5187 FIXED O2
```

All of these built on 2026-12-08 (`results/build-log-2026-12-08.txt`). Flashing and reading a result back are `python3 bench/run.py <board> <build>`, `run_live.py` and `read_mic.py`, which use the repository's probe lock and the board's connection file. They were not run on 2026-12-08.

## Not here

- A Zephyr module for the LP-MSPM0G5187 that carried this chain as a sample (I2S receive and I2C target drivers) is not in this folder: it needs a separate Zephyr workspace and SDK source tree, and its board results are not recorded here with logs.
- The onboard microphone on the G5187 (PCM1809 over I2S) produced levels that rose with a tone played from a laptop speaker, on an uncalibrated scale. That run's log was not kept, so no row records it.
- No part, current or price comparison. The chain's size and CPU share are the facts here.

## Where these facts come from

Bench runs 2026-11-11 and 2026-11-12 on one board of each type (the M33C321A is unit 2), TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, MSPM33 SDK 1.04.00.00, AM13E230 SDK 26.01.00.03. Host check and rebuilds 2026-12-08. Files: `results/`, `data/results/<board>.csv`, [experiment page](../../docs/experiments/2026-12-08-sound-level-meter-four-boards.md).
