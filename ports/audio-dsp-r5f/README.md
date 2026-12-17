# Can one Cortex-R5F core of the LP-AM243 run open-source audio blocks in real time?

Yes. Every block fits inside its frame time on one Arm Cortex-R5F core at 800 MHz on the LP-AM243 LaunchPad development kit, and the largest, RNNoise noise suppression with int8 weights, takes 69.1 percent of the core. Each block was measured alone, three fresh loads each, with its output checked against a reference: a host reference for the filter, FFT, codec, resampler, echo canceller, noise suppression, loudness and crossover blocks, and a plain reference in the same image for the mixes, gain law, compressor, delay, convolution and NLMS blocks. The blocks come from Opus 1.5.2, SpeexDSP 1.2.1, libebur128 1.2.6, RNNoise 0.2, CMSIS-DSP, and own code for mixes, limiter, compressor, delay, crossover, convolution and echo cancelling.

Contents: Terms, Results, Build, Run, If you see this, Limits, Next step. Every row, the TCM table and the timer recheck are in DETAILS.md; errors are in [FAQ.md](FAQ.md) and the [LP-AM243 FAQ](../../am243x/FAQ.md).

## Terms

See also the [vocab](../../docs/vocab.md) (CRC, FFT, TCM, SDK, Cortex-R5F).

- **Percent of one core**: the cycles of one call over the cycles the audio of that call lasts at 800 MHz. A 256-sample block at 48 kHz lasts 5.33 ms (4.27M cycles); a 480-sample frame lasts 10 ms (8M). Under 100 keeps up. The table uses the larger median of the 3 loads.
- **Biquad**: one second-order filter section.
- **Long FIR convolution (partitioned FFT)**: applying a long FIR filter by cutting it into 256-sample pieces and multiplying in the frequency domain.
- **NLMS echo canceller**: an adaptive filter that learns how the played signal comes back and subtracts it. "Time-domain" means it works sample by sample.
- **Gain law**: the rule that turns a measured level into the gain applied.
- **LUFS**: the loudness unit of the EBU R128 standard, integrated over the whole clip. **True peak (dBTP)**: the highest level after oversampling, in dB below full scale.
- **LSB**: the last bit of a 16-bit sample. **Float** and **fixed** name the arithmetic of a library build.

## Results

Core clock 799.998 to 799.999 MHz against the board's 25 MHz timer, in each of 28 logs. Code and data sat in cached RAM, caches warm, interrupts off. Loads of one block differ by at most 0.39 percent. Measured 2026-12-05 and 2026-12-13. Errors are fractions of peak against a reference. Frame: 256 samples at 48 kHz unless noted (480 and 960 samples are 10 and 20 ms).

| Block | Percent of one core | The check its output passed |
|---|---|---|
| float biquad, 10 sections, 1 / 2 / 8 channels | 0.95 / 1.90 / 7.61 | max error 4.6e-05 / 7.6e-05 / 7.4e-05 of peak |
| float FIR, 64 / 256 / 1,024 taps | 0.84 / 3.24 / 12.87 | max error 2.4e-07 / 3.5e-07 / 4.2e-07 of peak |
| real FFT, 256 / 1,024 / 4,096 points | 0.24 / 0.24 / 0.46 | max error 5.0e-08 / 7.7e-08 / 4.3e-08 of peak |
| SpeexDSP resampler 48 to 16 kHz, mono, float / fixed (480) | 3.04 / 3.15 | equal to host, CRC-32 equal |
| SpeexDSP echo canceller, 200 ms tail, float (480) | 39.38 | within 1 LSB of host; 1548 of 28.8k samples differ (a tolerance, not a CRC) |
| SpeexDSP echo canceller, 200 ms tail, fixed (480) | 35.94 | equal to host, CRC-32 equal |
| libebur128 loudness meter, stereo | 18.07 | -19.993 LUFS, -20.000 dBTP, same as a Mac build |
| Opus decode, stereo 96 kbit/s, float / fixed (960) | 3.91 / 3.61 | equal to host, CRC-32 equal |
| Opus decode, mono 32 kbit/s, float / fixed (960) | 2.80 / 2.63 | equal to host, CRC-32 equal |
| 6-to-2 mix / 8x8 routing / 6-to-8 mix | 0.27 / 1.36 / 1.07 | identical to reference |
| peak limiter gain law, 8 channels linked | 0.56 | identical to reference |
| compressor, 6 channels, level every 64 samples | 0.31 | error 5.8e-06 of peak |
| delay line, 100 ms, 8 channels | 0.82 | bit-exact at a delay of 4.8k samples |
| crossover, 80 Hz fourth-order: high-pass on 5 channels, low-pass sum added to a 6th | 2.03 | error 4.2e-05 of peak |
| long FIR convolution, 4,096 taps, 1 channel | 5.10 | error 2.1e-06 of peak |
| long FIR convolution, 1,024 taps / 4,096 taps, 8 channels | 18.10 / 42.16 | error 1.0e-06 / 4.4e-06 of peak |
| NLMS echo canceller, 256 / 512 taps | 18.84 / 37.30 | error 3.6e-04 / 3.4e-04 of peak |
| RNNoise, small int8 weight file (480) | 69.11 | CRC-32 `ae399ce2` of all 80 frames, equal to a scalar host build |

Every row passed in 3 of 3 loads; the logs are `logs/<image>-r1.log` to `-r3.log` and `logs/check-*.txt`. With code and tables in TCM only the 4,096-point FFT changes much (0.35 against 0.46; see DETAILS.md).

## Build

Toolchain as logged in `logs/build-all.txt`: TI Arm Clang 4.0.4.LTS, `-O3`, Thumb, MCU+ SDK 12.01.00.33, SysConfig 1.27.0. CMSIS-DSP comes from the SDK; the other libraries are fetched by exact commit and not stored here (`SOURCE.md`). Set `SDK`, `CG` and `SYSCFG` when the tools sit elsewhere.

```bash
cd ports/audio-dsp-r5f
./fetch.sh
./build.sh mix
```

`fetch.sh` needs git, curl and a network. `build.sh` ends with `built build/mix/mix.out` and never touches a probe or a board. The nine image names are `dsp-ram`, `dsp-tcm`, `mix`, `speex-float`, `speex-fixed`, `ebur`, `opus-float`, `opus-fixed` and `rnn-ram`; all nine built (`logs/build-all.txt`).

## Run

`tools/ram_run.js` loads images into the RAM of R5F core 0 from CCStudio's scripting shell, boot switches as shipped (QSPI boot, per its header; switch positions not recorded). Console: UART0 at 115200. Nothing is written to flash.

You supply three things: `FRL_CCXML`, a CCStudio target configuration (`.ccxml`) for the LP-AM243's XDS110 probe, made in CCStudio or exported from a debug session (none is stored here; `tools/conn.js`); `FRL_CCS_RUN`, the `ccs/scripting/run.sh` of your CCStudio install (the logs used CCStudio 21); and `FRL_PORT`, the probe's console port.

```bash
export FRL_CCXML=/path/to/your.ccxml
export FRL_CCS_RUN=/path/to/ccstudio/ccs/scripting/run.sh
export FRL_PORT=/dev/cu.usbmodem<probe serial>1
./run3.sh mix
```

`run3.sh` makes three fresh loads and writes `logs/mix-r1.log` to `-r3.log`. Each log ends with a line `DONE` and holds one `CHECK` line per block, such as `CHECK mix_6to2 err_over_peak_x1e9=0 tol_x1e9=1000 PASS`. The Speex and Opus images print `CHK` lines with `n_diff=0` when the output equals the host.

Host checks (Python 3 with numpy):

```bash
python3 -I host/check_dsp.py logs/dsp-ram-r1.log
python3 -I host/check_bass.py logs/mix-r1.log
host/check_rnnoise.sh logs/rnn-ram-r1.log
host/check_ebur.sh logs/ebur-r1.log
```

- `check_dsp.py` prints nine lines ending `finite=True`.
- `check_bass.py` prints `bassmgmt51 max error 2.491e-05, peak 0.594, error over peak 4.193e-05 PASS`.
- `check_rnnoise.sh` prints a default-build line and a scalar-build line. The scalar line must read `SNR inf dB, max abs diff 0, identical samples 19200 of 19200`; the default line reads `SNR 28.9 dB` and is not a failure.
- `check_ebur.sh` prints a `host:` and a `board` line; the two `EBUR` lines are equal.

## If you see this

- `Error -1170 @ 0x0 ... Unable to access the DAP`: the debugger could not reach the chip. Cause unknown; suspected: no power to the SoC. Power the board, reset it, load again.
- `load failed:` after about two minutes, stack trace through `syncAgent.js`: the scripting call timed out on a loaded Mac. Point `FRL_RAM_RUN` at a copy of `tools/ram_run.js` with a larger `setScriptingTimeout`.
- `fatal error: 'os_support.h' file not found` while compiling RNNoise: keep `src/rnncfg/shim` on the include path.

## Limits

- One block per image, nothing else running, no interrupts, no DMA, no second core on the same memory. The blocks were not run together, so the percentages are not a budget for a chain.
- Images ran from RAM, loaded by the debugger; nothing was timed from flash.
- The limiter figure is the cost of a gain law, not a finished limiter: no look-ahead, so a 0.50 input peak at threshold 0.25 leaves a 0.39 output peak (`logs/mix-r1.log` line 53).
- The RNNoise figure is a cost figure. The small weight file is built with int8 weights only (`DISABLE_DEBUG_FLOAT` in `src/rnncfg/config.h` compiles out the float copies) and its output equals a scalar host build of the same sources. Its audio quality was not measured here. Worst frame: 69.4 percent.
- The loudness meter has no loudness-range mode: it was left out as too large for the on-chip RAM by estimate, not by a failed build ([FAQ.md](FAQ.md)).
- Why the convolution and NLMS cancellers cost what they do was not isolated.
- One board, one probe, one compiler, one SDK, an Arm Mac host. Plain C only. 48 kHz only, on generated test clips with fixed seeds (`src/*_data.h`, `host/gen_data_dsp.py`); the generators of the Speex and Opus clips are not included. Python and numpy versions were not logged.

## Next step

Put two blocks in one image, for example the loudness meter and the 8-channel convolution, and time the pair: a chain needs that number and this page does not have it.
