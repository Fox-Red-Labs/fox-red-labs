# AI assistant notes: audio DSP and codec blocks on a Cortex-R5F of the LP-AM243

Terms: [vocab](../../docs/vocab.md), and the Terms list in [README.md](README.md) (NLMS, biquad, long FIR convolution, LUFS, true peak, gain law).

Each line comes from a run; the log is named.

- Cycle counts come from the core's cycle counter: an empty block reads 6 cycles, 1000 dependent adds in ARM state read 1009, and the counter against the 25 MHz timer gives 799.998 to 799.999 MHz (`logs/mix-r1.log` lines 3, 13 and 15; first `CLOCK` line of each log).
- A dependent float add, multiply or multiply-accumulate takes 3 cycles (3009, 3009 and 3010 for 1000), an independent add 1 (1012 for 1000) (`logs/mix-r1.log` lines 9 to 12).
- Straight-line Thumb code in a chain measured 7.93k cycles for 1000 adds against 1009 in ARM state (`logs/mix-r1.log` lines 6 and 13).
- The medians of one block over 3 fresh loads differ by at most 0.39 percent, the largest being the 4,096-point FFT in cached RAM (`logs/dsp-ram-r1.log` to `-r3.log`, line 1158).
- The fixed-point builds are faster than the float builds on this core for the SpeexDSP echo canceller (2.88M against 3.15M cycles) and for Opus stereo decode (578k against 626k) (`logs/speex-fixed-r1.log` and `logs/speex-float-r1.log` line 19; `logs/opus-fixed-r1.log` and `logs/opus-float-r1.log` line 18).
- The SpeexDSP float echo canceller is within 1 LSB of the host reference but not equal: 1548 of 28.8k samples differ, CRC-32 differs (`logs/speex-float-r1.log` line 20). The fixed build and both resampler builds are equal (`logs/speex-fixed-r1.log` lines 18 and 20).
- Code and tables in TCM change only the 4,096-point FFT much: 238k cycles against 316k in cached RAM (`logs/dsp-tcm-r1.log` and `logs/dsp-ram-r3.log` line 1158).
- RNNoise 0.2 does not compile for the R5F as released: its `vec.h` includes `os_support.h`, which only Opus ships. Keep `src/rnncfg/shim` on the include path (`logs/rnnoise-without-shim.txt`).
- The RNNoise image output equals a host build only when the host build has NEON off and no fused multiply-add: CRC-32 `ae399ce2` on the board and on that host build; a default Arm-Mac build gives 28.9 dB SNR and `71ef9fa8` (`logs/check-rnnoise.txt`).
- The RNNoise image prints one `FRAME` line per few frames and an `INFO` line with the CRC-32 of all 80 output frames; compare that CRC first (`logs/rnn-ram-r1.log` lines 16 to 22).
- The loudness meter was built without loudness-range mode, and a build with it was not tried: the source comment estimates its 3 s window of doubles at 2.2 MB, more than the on-chip RAM; no build log shows the failure (`src/bench_ebur.c` line 12; `logs/ebur-r1.log` line 16 shows `LRA_LU_x1000=0`).
- The board-side check of the loudness meter is the `EBUR` line; a Mac build of `src/bench_ebur.c` with `HOST_BUILD` prints the same line (`logs/check-ebur.txt`).
- `Error -1170 @ 0x0 ... Unable to access the DAP` stopped one load (the third attempt on 2026-12-13). Cause unknown (suspected: no power to the SoC); no log records the power state (`logs/load-fail-2026-12-13-dap-1170.txt`).
- A heavily loaded Mac (load average 60 to 75) made the debugger's 120 s scripting call time out twice; the third attempt used a copy of `tools/ram_run.js` with a 500 s timeout and got past the timeout to the -1170 error (`logs/load-timeouts-2026-12-13.txt`, `logs/load-fail-2026-12-13-dap-1170.txt`).
- Hold the serial port open before the load starts and read to the `DONE` line; `host/run_image.py` does this (`logs/mix-r1.log` ends with `DONE`).
- A second time base confirms the counter: six blocks timed over 100 or 200 back-to-back calls on the 25 MHz timer agree with the counter's medians within 0.22 percent (`logs/mix-recheck-run.log` lines 85, 289, 298, 307, 317, 327).
- Build only, nine images, no board: `./fetch.sh` then `./build.sh <image>` (`logs/build-all.txt`).
- The RNNoise image is built with int8 weights only (`DISABLE_DEBUG_FLOAT`, `src/rnncfg/config.h` line 8) and its CRC-32 equals a scalar host build; its audio quality was not measured, so treat its 69.1 percent as a cost figure (`logs/check-rnnoise.txt`).
- Set `FRL_CCS_RUN` to the CCStudio `ccs/scripting/run.sh` before `run3.sh`; `host/run_image.py` has no default path.
