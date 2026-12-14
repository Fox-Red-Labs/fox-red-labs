<!-- experiment
id: E364
board: LP-MSPM0G3519, LP-MSPM0G5187, LP-MSPM33C321A, LP-AM13E230
date: 2026-12-08
status: line found
reached: run
line: Works for the arithmetic and the CPU budget, from a stored stream: a fixed-point chain from 1-bit PDM at 2.304 MHz to an A-weighted level read 100.0 dB(A) on all four boards for one stored synthetic stream, the value the Mac build reads, at 45.3 % of an 80 MHz Cortex-M0+. Should work, not yet shown, as a sound measurement: no microphone is wired and no calibrated sound source or current meter was used.
stop: ours
page: none
-->
# Sound level meter on the LP-MSPM0G3519, LP-MSPM0G5187, LP-MSPM33C321A and LP-AM13E230: PDM stream to A-weighted dB

**Short answer.** The integer chain runs on the LP-MSPM0G3519, LP-MSPM0G5187, LP-MSPM33C321A and LP-AM13E230 and every run read 100.0 dB(A) for the same stored test stream, which is the value the Mac build reads. On a Cortex-M0+ at 80 MHz it uses 45.3 % of the CPU for real-time audio, about 15 kB of flash and 17 kB of RAM. The input was a stored synthetic stream (a 1 kHz sine at -20 dBFS, made on a Mac), not a microphone. Nothing here compares the reading with a calibrated sound source, and no current was measured.

Terms: [vocab](../vocab.md). PDM is pulse-density modulation, the 1-bit stream a digital MEMS microphone outputs. dB(A) is a level weighted to how the ear responds. dBFS is decibels below the largest value the chain can hold. 1 kB = 1,024 bytes. Code, scripts and logs: [portability/sound-level/](../../portability/sound-level/README.md).

**Question.** Can one C implementation of a microphone-to-dB(A) chain, written without floating point or a 64-bit multiply, run in real time on a Cortex-M0+ and give the same level on the Cortex-M33 boards?

**What was tried.** Four stages, in `portability/sound-level/core/ns.c`:

| Stage | What it does | Cost on the 80 MHz M0+ (millions of cycles per second of audio) |
|---|---|---|
| Decimation 1 | Order-4 CIC, decimation 24, as a 96-tap FIR on twelve 256-entry byte tables: 2.304 MHz to 96 kHz | 12.3 |
| Decimation 2 | 33-tap FIR, decimation 2, also corrects the CIC droop: 96 kHz to 48 kHz | 12.7 |
| A-weighting | Four first-order high-pass and two first-order low-pass sections, 16-bit coefficients, 32-bit multiplies | 7.8 |
| Level | Mean square over 6 k samples (125 ms), one `log10f` per window, 0.1 dB steps | 2.8 |

Timed as one call per 1 ms block the total is 36.2 million cycles per second of audio, 45.3 % of 80 MHz (the four stages timed alone add to 35.6) (source `portability/sound-level/results/results.csv`, G3519 fixed -O2 row). A float build of the same chain exists for cores with an FPU.

Four kinds of test:

1. **Host check, Mac, repeated 2026-12-08.** `python3 portability/sound-level/test/run_host.py` printed PASS for both builds. Sine tones from a 2nd-order sigma-delta modulator, checked against the expected level (a sine of amplitude a at frequency f reads 20 log10(a) + A(f) + 120 dB(A)).
2. **Timing image on four boards, 2026-11-11 and 2026-11-12.** `bench/main.c` feeds a stored 20 ms PDM vector (1 kHz, -20 dBFS) 50 times as 1 ms blocks, times each stage with the cycle counter and reads the result struct back over the probe. TI Arm Clang 5.1.1.LTS, bare metal, code in flash. One board of each type. The LP-MSPM33C321A was unit 2 of two. The LP-AM13E230 is prototype silicon.
3. **SPI loopback capture on the LP-MSPM0G3519.** `bench/live.c` sends the stored vector out of SPI1 by DMA with the SPI's internal loopback on, receives it into a ring by a second DMA channel and runs the chain on blocks from the ring.
4. **Onboard microphone on the LP-MSPM0G5187** (reported, log not kept). `bench/mic.c` reads the board's PCM output over I2S by DMA and runs the weighting and level stages.

**How far it got.** Verified on the stored stream for tests 1 to 3, with the limits below. Test 4 is a report with no kept log.

| What | Result | Evidence |
|---|---|---|
| Level on every board | 100.0 dB(A) in 8 of 8 level windows of every run, the Mac value; 18 runs on the four boards | `results/results.csv` (column `level_matches_host`), rows `sound_level_reading_dba` |
| CPU share at 80 MHz, G3519 and G5187, fixed -O2 | 45.26 % and 45.25 % (36.21 and 36.20 million cycles per second); worst 1 ms block 52.6 % of 1 ms | rows `sound_level_cpu_load`, `sound_level_worst_block_pct` |
| G3519 at 32 MHz, fixed -O2 | 103.2 %: does not keep up | row `sound_level_cpu_load`, variant `fixed-o2-32mhz` |
| G3519 optimisation at 80 MHz | -O2 45.3 %, -O3 46.4 %, -Os 57.2 % | same test, variants `fixed-o3-80mhz`, `fixed-os-80mhz` |
| M33C321A fixed, float | 160 MHz: 13.9 %, 19.7 %. 32 MHz: 53.8 %, 85.0 % | same test |
| AM13E230 fixed, float | 200 MHz: 8.9 %, 13.9 %. 100 MHz: 17.2 to 17.3 %, 27.4 %. 32 MHz: 53.6 %, 84.9 % | same test |
| Cycles on the two M33 parts at 32 MHz | 17.2 million fixed on both, 27.2 float on both, within 0.5 %: the same compiler counts the same cycles | `sound_level_cycles_per_s` |
| Flash cost at speed | AM13E230 at 200 MHz 17.8 million cycles fixed against 17.2 at 32 MHz with 0 wait states; M33C321A at 160 MHz 22.2 against 17.2. Which cache effect explains the difference was not tested | same test |
| Fixed image size, G3519, G5187 | 15.0 kB and 14.8 kB flash, 17.0 kB and 17.0 kB RAM, rebuilt 2026-12-08 | `sound_level_flash_bytes`, `sound_level_ram_bytes`, `results/build-log-2026-12-08.txt` |
| Weighting, Mac test | Within 0.15 dB of the analog A curve from 20 Hz to 12.5 kHz, -0.30 dB at 16 kHz, -10.68 dB at 20 kHz, both builds | `test/host_results.json` |
| Level linearity, 1 kHz, Mac test | 0.0 dB error from -6 to -60 dBFS, 0.2 dB at -70, 2.1 dB at -80 (the test source's own noise) | same file |
| Bypassed weighting would fail | A 100 Hz tone reads 19.2 dB below the 1 kHz tone, as A-weighting requires | same file |
| Call size | 3, 9, 288 and 3000-byte calls give the same level | same file |
| SPI loopback, G3519, phase 1 | 2,000 of 2,000 blocks equal the vector, no overflow, chain 45.1 % of the CPU, 2.353 Mbit/s computed from cycles | rows `sound_level_live_*`, `results/results-live.csv` |
| SPI loopback, G3519, phase 0 | 0 of 2,000 blocks differ, but the clock pauses 1.5 bit times after each byte (1.982 Mbit/s), which a PDM microphone cannot take | same rows, variant `phase0-80mhz` |
| First weighting filter, G3519 | Biquads with 64-bit sums: 174 % of the 80 MHz CPU for the whole chain, 96 % of it in the weighting alone | `results/results-first-version-64bit.csv` |
| Onboard microphone, G5187 | Reported: the level rose with a 1 kHz tone from a laptop speaker. Log not kept, so no number is given | no row |

**Expected against measured.** The expectation for the M0+ rerun was 45 % or less at 80 MHz; it measured 45.3 %, 0.3 points over. The expectation for the AM13E230 at 200 MHz was about 21 million cycles fixed, 3 million either way; it measured 17.8 million, because the cache hid the wait states better than assumed. At 32 MHz the expectation of 15.5 to 19 million held (17.15).

**The line.** Status of each claim a reader might make, with the blocker where there is one:

| Claim | Status | Blocker or limit |
|---|---|---|
| The fixed chain gives the same level on four chips, for the stored stream | Works | One board of each type, one or two runs per setting, one input level |
| Real time on a Cortex-M0+ at 80 MHz | Works | 45.3 % of the CPU at -O2 for the chain alone (one run per board) |
| Real time on a Cortex-M0+ at 32 MHz | Not for this chip | CPU: 103.2 % at 32 MHz with the -O2 integer build, one run; -O3 and -Os were not tried at 32 MHz and were slower at 80 MHz |
| Level from a PDM microphone through SPI with DMA on the G3519 | Should work | The SPI, DMA and CPU budget are proven by loopback. No microphone was wired. 80 MHz / 34 is 2.353 MHz, 2.1 % above 2.304 MHz, and an exact clock needs a PLL setting that was not set up. A scope on the clock line has not confirmed the clock is continuous |
| Level from the G5187's onboard microphone | Could work | The path is built and a run was reported, but the log was not kept and the scale is not calibrated |
| A reading in dB SPL | Could work | No calibrated sound source or reference meter was used. `NS_CAL_DB` 120 assumes a microphone of -26 dBFS at 94 dB SPL, an assumption about the part |
| Class 1 weighting accuracy of the whole chain with a real microphone | Could work | The class 1 limits in the test script were written from memory, not from the standard, and the microphone's own response is not in the chain |
| Run current, battery life | Could work | No current meter was used. The CPU shares above are the only power-related numbers, and they are time, not current |

**What the 100.0 dB(A) was.** A stored vector of 20 ms of PDM (5.6 kB), made by `test/ns_host tone 1000 0.1 0.02` on a Mac, which runs a 1 kHz sine of amplitude 0.1 (-20 dBFS) through a 2nd-order sigma-delta modulator. Rebuilding it on 2026-12-08 reproduced the committed file byte for byte. The bench program replays it. With A-weighting 0 dB at 1 kHz and the calibration constant 120, the expected reading is 100.0, and every board read it. The agreement says the integer chain computes the same thing as the Mac build on each core. It does not say the chip reads 100 dB SPL for a 100 dB SPL sound.

**Not measured.**

- Accuracy against a calibrated acoustic source (a reference meter or a 94 dB SPL calibrator).
- Current draw or energy per window, with or without sleep between blocks.
- A PDM microphone wired to a board: its data timing against the clock, its noise floor and its response.
- An exact 2.304 MHz clock on any board.
- Level accuracy below -60 dBFS: the Mac test source's own noise limits it.
- The M33 builds with their code in RAM, and flash wait states on the M33C321A beyond the two settings run.

**Next, for a bench session.** A PDM microphone wired to the G3519's SPI would move the microphone row from Should work to Works. A 94 dB SPL calibrator read against `NS_CAL_DB` would settle the dB SPL row. A current meter on the supply would fill the missing power number. Each is its own run.

**Files.** Code and scripts: [portability/sound-level/](../../portability/sound-level/README.md). Rows: `data/results/mspm0g3519.csv`, `mspm0g5187.csv`, `mspm33c321a.csv`, `am13e230.csv`, tests `sound_level_*`.
