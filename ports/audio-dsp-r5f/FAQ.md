# Audio DSP and codec blocks on a Cortex-R5F of the LP-AM243: questions

Terms: [vocab](../../docs/vocab.md), and the Terms list in [README.md](README.md).

### The load stops with `fatal: CS_DAP_0: Error connecting to the target: (Error -1170 @ 0x0) Unable to access the DAP.` What now?

The debugger could not reach the chip. The cause was not recorded; the suspicion is no power to the SoC, and no log shows the power state. Power the board, reset it, and load again. The message itself adds: reset the device, power-cycle the board, or try more reliable JTAG settings. `logs/load-fail-2026-12-13-dap-1170.txt`.

### `run_image.py` prints `load failed:` after about two minutes and a stack trace through `syncAgent.js`. Is the board broken?

Not in the recorded case. The debugger's scripting call that opens the probe configuration timed out at 120 s while the Mac load average was 60 to 75. Run the load when the Mac is idle, or point `FRL_RAM_RUN` at a copy of `tools/ram_run.js` with a larger `setScriptingTimeout` (500 s was the value in the third attempt). `logs/load-timeouts-2026-12-13.txt`, `logs/load-fail-2026-12-13-dap-1170.txt`.

### Compiling RNNoise stops with `fatal error: 'os_support.h' file not found`. Where is the header?

RNNoise 0.2's `vec.h` includes an Opus header that its own tree does not ship. Add `src/rnncfg/shim` to the include path; it defines the three macros used (`OPUS_CLEAR`, `OPUS_COPY`, `OPUS_MOVE`). `build_rnn.sh` does this. `logs/rnnoise-without-shim.txt`.

### The board's RNNoise output does not equal my host build. Which build should I compare with?

A host build with NEON off and no fused multiply-add: its output has CRC-32 `ae399ce2`, the same as the board. A default build on an Arm Mac uses NEON and fused multiply-add and differs (SNR 28.9 dB, 10,439 of 19.2k samples identical in the last 40 frames). `host/check_rnnoise.sh` builds both. `logs/check-rnnoise.txt`.

### The SpeexDSP float echo canceller prints `CHK aec_float n=28800 max_abs_diff_lsb=1 n_diff=1548` and two different CRCs. Is it wrong?

No. It is within 1 LSB of the host reference in all 3 loads, so it is not bit-exact; the float arithmetic differs from the host's in the last bit. The fixed-point build is equal to the host (`n_diff=0`). `logs/speex-float-r1.log` line 20, `logs/speex-fixed-r1.log` line 20.

### Does the loudness meter give loudness range?

No. It reports integrated loudness, sample peak and true peak. libebur128's loudness-range mode keeps a 3 s window of doubles, 2.2 MB by estimate (3 s at 48 kHz, stereo, 8 bytes a sample). That is more than the core's on-chip RAM next to the true-peak buffers. It was left out on that estimate, and no build with it was tried, so `EBUR_MODES` in `src/bench_ebur.c` leaves it out and the `EBUR` line shows `LRA_LU_x1000=0`. `logs/ebur-r1.log` line 16.

### Is the RNNoise int8 build good enough to ship?

Not shown here. The cost figure (69.1 percent of the core) is for a weight file built with int8 weights only: `DISABLE_DEBUG_FLOAT` in `src/rnncfg/config.h` compiles out the float copies. The board output equals a scalar host build of the same sources (CRC-32 `ae399ce2`). The audio quality of the output was not measured. `logs/check-rnnoise.txt`.

### The percentages are low. Can I run all the blocks at once?

Not from this data. Each block ran alone, one per image, with no interrupts, DMA or second core. Adding the percentages is not a budget: caches, memory and interrupts of a real chain were not measured. `logs/mix-r1.log`.

