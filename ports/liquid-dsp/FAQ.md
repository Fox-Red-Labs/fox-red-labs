# liquid-dsp on the LP-AM13E230: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the run it comes from. Checked 2026-12-13.

### The build stops with `fatal error: 'unistd.h' file not found`. What now?

The chip's C library has no POSIX `unistd.h`, and liquid-dsp only includes it (`logging.c`, `runtime.c`, `libliquid.c`). Put an empty `unistd.h` on the include path of the library files only, as `board/shim/unistd.h` does (`logs/size.txt` is from the build that then linked).

### The link stops with `undefined symbol posix_memalign`. What now?

`memory.c` calls it for FFT buffers, and the chip's C library has `memalign` but not `posix_memalign`. Add `int posix_memalign(void** p, size_t a, size_t n) { *p = memalign(a, n); return *p ? 0 : 12; }` (`board/shim.c`). Memory from `memalign` goes back with `free()`, which is what liquid-dsp calls.

### The Mac link stops with `symbol(s) not found` for `_matrixf_mul`, `_liquid_log`, `_liquid_build_info` and similar. Which files?

The library's own object lists are wider than the blocks you call: polynomial code uses the matrix files, errors use `logging.c`, and `runtime.c` uses `libliquid.c`. Use the list in `sources.txt` (56 files); the board link drops the unused code.

### The board's output differs from the Mac's in the last digits. Is that a bug?

No. The library builds tables and filter coefficients with `sinf` and `cosf`, and the two C libraries round some results differently. Compare the normalized error against a bound written before the run; here it was at most 3.1e-07 against 1e-5 to 1e-4 (`logs/host-run1.txt`). Equal bits would need the same libm on both sides.

### The outputs differ by more than 1e-5 and look unrelated, or differ run to run.

The two sides did not start from the same input or did not round the same way. Make inputs from integers and exact adds (not `rand()` or `sinf`), and build both sides with `-ffp-contract=off`. A fused multiply-add on the M33 changes the last bit of every filter output.

### The AGC block takes 8.1k cycles per sample, or the Kaiser design takes 54 million cycles. Is something wrong?

Slow, not wrong. The chip's FPU is single precision and liquid-dsp calls double `log10` (AGC, every sample) and double `log` (Kaiser, 10,240 times). A double `log` costs 4.8k cycles and `log10` 6,901 (`logs/slow-diag-micro-run1.txt` lines 15 and 16); they are 97 and 94 percent of the two blocks (`logs/slow-diag-summary.txt` lines 17 and 5). Build with `VARIANT=sp ./build.sh`, which renames the two references to float shims in the compiled objects: AGC 1.7k cycles a sample, Kaiser 11.5 million cycles, outputs within 3.07e-07 of the Mac (`logs/slow-variants-table.txt`).

### The 256-point FFT takes 332k cycles. Why?

liquid uses mixed radix, and its DFT-16 codelet multiplies by double constants: 80 percent of the cycles are soft-double calls (`logs/slow-diag-summary.txt` line 13). No compiler flag changes it (`logs/slow-compiler-tests.txt`; `VARIANT=fast` gains 8 percent, `logs/slow-variants-table.txt` line 6). An `f` suffix on the constants in `fft_dft.proto.c` would, but this port leaves upstream untouched.

### Does `-fsingle-precision-constant`, `-ffast-math` or `--wrap` help on this chip?

No. TI Arm Clang ignores the first with a warning, `-ffast-math` keeps the double calls, and tiarmlnk rejects `--wrap` (`logs/slow-compiler-tests.txt`). Rename symbols in the compiled objects with `tiarmobjcopy --redefine-sym` (`build.sh`).

### The 41-tap FIR takes 423 cycles a sample. Can flash wait states or the cache be the cause?

Not with the cache on. The loop costs 6.90 cycles a tap from flash and from RAM_C, 26.12 with the cache off, and 8.90 with the data in RAM_C (`logs/slow-diag-micro-run1.txt` lines 28 to 32); four partial sums would take 4.49 (line 40).

### `flash.sh` ends with `Failed: Target is not halted` after `Program verification successful`. Did the write fail?

No. The image ran and all 13 blocks passed afterwards. Cause not traced (`logs/flash.txt`, `logs/host-run1.txt`).

### `frl restore` stops with `unexpected manufacturer ID in DID=0x00000000` or `Timeout waiting for flash command completion`.

Write the backup with DSLite instead. Make a hex file from `main-flash.bin` (base address 0), run `DSLite flash -c <ccxml> -e -f -v <hex>` with no `-r` or `-u`, read the flash back with `frl backup` and compare sha256 with the backup, then toggle reset with `xds110reset -a toggle -d 100`. It failed twice with `frl restore` here and the DSLite write read back equal (`logs/restore.txt`, `logs/restore-try2.txt`, `logs/restore-readback.txt`). Do not start the board before the read-back matches.
