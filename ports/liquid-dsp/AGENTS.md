# What should an assistant know before running liquid-dsp on the LP-AM13E230?

Short answer: build the library from `third-party/liquid-dsp/` with `-ffp-contract=off` on both the chip and the Mac, give it a hand-written `liquid.config.h`, and compare outputs by normalized error, not by equality. Every line below comes from a run of the port in this folder; the log is named in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, AM13E2x SDK 26.01.00.03, liquid-dsp v1.8.4.

## Do this

- Build with `ports/liquid-dsp/build.sh`; the image is 179.3 kB of flash and sits in the first bank (`logs/size.txt`, `logs/preflight.txt`).
- Take the probe lock for every board operation and back the board up first; flash with `flash.sh`, which ends with `Failed: Target is not halted` after `Program verification successful` (tag Unknown) (`logs/flash.txt`, `logs/backup.txt`).
- Hold the console open with pyserial at 2,000,000 baud on `/dev/cu.usbmodem<serial>1`, send the byte `R`, and read until `B end` (`logs/host-run1.txt`).
- Compile both sides with `-ffp-contract=off`; without it the M33 fuses multiply and add and the Mac does not (`build.sh`, `host/build_ref.sh`; the compared outputs then agree to 3.1e-07, `logs/host-run1.txt`).
- Make test inputs from integer arithmetic and exact float adds; the noise is a sum of 12 uniform integers-to-float values, not `rand()` (`board/ld_test.c`, QPSK errors 10 of 390 on both sides in `logs/host-run1.txt`).
- Compare by normalized error: max|board - mac| over max|mac| per block, bounds 1e-5 to 1e-4; integer outputs exact (`logs/host-run1.txt`, worst 3.1e-07).

## Facts

- The library needs one generated header, `liquid.config.h`; a hand-written one with logging and SIMD off works (`board/liquid.config.h`, `logs/size.txt`).
- The chip's C library has no `unistd.h` and no `posix_memalign`; an empty header and a 3-line wrapper over `memalign` are enough, and `free()` accepts the result (`board/shim/unistd.h`, `board/shim.c`, `logs/host-run1.txt` FFT blocks run).
- `liquid_error` text is switched off with `-DLIQUID_SUPPRESS_ERROR_OUTPUT=1`, so no error ever prints on the chip (`build.sh`).
- Stack high-water mark is 7.0 kB of 24.0 kB for all six blocks; the heap is 32.0 kB and no allocation failed (`logs/host-run1.txt`).
- Cycle counts were identical to the cycle in 3 runs, including after a probe reset (`logs/host-run1.txt`, `logs/host-run2.txt`, `logs/host-run3.txt`).
- Costs in cycles: FIR 41 taps 423 per sample, IIR 6th order 132, NCO mixer 68, 256-point FFT 332,382, AGC 8.1k per sample, Kaiser design of 41 taps 54,285,289 (`logs/host-run1.txt`).
- libm per call: `sinf` 62, `cosf` 429, `logf` 101, `expf` 97, `powf` 520, `sqrtf` 22; the double `log` costs 4,783 and `log10` 6,901 (`logs/libm-cycles.txt`, `logs/slow-diag-micro-run1.txt` lines 15 and 16).
- The FPU is single precision, so every `double` operation is a runtime call of 118 to 1.0k cycles (`logs/slow-diag-micro-run1.txt` lines 10 to 12).
- Slow blocks and their cause: AGC is the double `log10` in `agc_crcf_get_rssi`, called every sample (97 percent of the cycles); Kaiser design is the double `log` in `liquid_lngammaf` (94 percent); the 256-point FFT is double constants in the DFT-16 codelet (80 percent); FIR and QPSK filters make no double call and cost 6.90 cycles a tap (`logs/slow-diag-summary.txt` lines 5, 13, 17; `logs/slow-diag-micro-run1.txt` line 39).
- liquid picks mixed radix for 256 and 240 points, not radix 2 (`logs/slow-diag-summary.txt` line 13; `third-party/liquid-dsp/src/fft/src/fft_utilities.c` lines 54 to 62).
- Do not run the FIR from RAM or put its data in RAM_C: with the cache on, flash and RAM_C code run alike and RAM_C data is slower (`logs/slow-diag-micro-run1.txt` lines 28 to 31).
- TI Arm Clang ignores `-fsingle-precision-constant`, `-ffast-math` does not shrink double math, tiarmlnk rejects `--wrap`; rename undefined symbols in the compiled objects with `tiarmobjcopy --redefine-sym` instead (`logs/slow-compiler-tests.txt`, `build.sh`).
- `VARIANT=sp ./build.sh` (log and log10 to float shims): AGC 1.7k cycles a sample, Kaiser 11,521,552, same outputs within 3.07e-07, 182.2 kB flash (`logs/slow-variants-table.txt`, `logs/slow-size-variants.txt`). `VARIANT=fast` adds reassociation flags: NCO 41, QPSK demodulate 40 cycles a symbol, FIR 411, still 13 of 13 within 3.25e-07.
- The sp, fast and diag images were flashed with `flash.sh` and the board restored with DSLite and read back equal (`logs/slow-flash-sp.txt`, `logs/slow-restore-readback.txt`).
- Do not call `liquid_firdes_kaiser` or build an AGC-driven loop in a time-critical path without the sp variant or a float `log10` (`logs/host-run1.txt`, `logs/host-sp-run3.txt`).

## Restore on this board

- `frl restore` failed twice in a row the first attempt with `unexpected manufacturer ID in DID=0x00000000`, the second with `Timeout waiting for flash command completion`; write a hex made from the backup's `main-flash.bin` with DSLite (no `-r` or `-u`), read back with `frl backup`, compare the sha256, then toggle reset with `xds110reset` (`logs/restore.txt`, `logs/restore-try2.txt`, `logs/restore-dslite.txt`, `logs/restore-readback.txt`).
