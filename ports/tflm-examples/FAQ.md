# TFLM examples and CMSIS-NN unit tests on the LP-AM13E230: questions

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [LP-AM13E230 FAQ](../../am13e230/FAQ.md).

## Writing and restarting the board

### `Error -614` after a write, and every connect fails

Unplug the USB cable and plug it in again, then check for a stale GSC VTOR_NS and fix it with `bash tools/recovery/am13_vtor_fix.sh <probe serial> <log folder>` (steps in the [LP-AM13E230 FAQ](../../am13e230/FAQ.md)). On 2026-12-07 the first image written with `flash.sh` (DSLite `-r 1 -u`, reset after the write) verified, then the chip stopped answering: `Error -614`, boot diagnostic 0x07, no access to the memory port. `xds110reset`, a wait-for-debug hold (`host/wait_for_debug.tcl`) with a known-good image written and then the backed-up image written (both verified), and a NONMAIN read-back identical to the backup did not cure it, so the image alone is not the cause. The board answered again after a power cycle (observed, not saved). VTOR_NS was not read that day. A boot loop on 2026-12-08 had GSC VTOR_NS at 0x20000000 (the SRAM base, all zero), survived every reset type and was cleared by a USB unplug; its record names the `-r 1 -u` write of 2026-12-07 as the likely source, not proven. After that day every write used no reset flags (`DSLite flash -f -v <image>`) followed by `xds110reset -a toggle -d 100 -s <probe serial>`, and none of about 30 later writes locked the chip (`am13e230/FAQ.md`). `logs/recovery/openocd-attach-examination-failed.txt`, `am13e230/bench/logs/recovery-2026-12-08/README.md`.

### `Memory write failed` during a DSLite write

Write again. DSLite sometimes times out on a write; `host/run_cmsisnn_all.sh` retries up to 3 times and counts a write only after `verification successful`. The chip kept answering the debugger. The full message text and the number of occurrences were not saved. `host/run_cmsisnn_all.sh` header comment.

### The image is written but the board stays silent

Write the image again, restart it, and run the host script again. The driver script notes one silent first run on 2026-12-08 in which the image on the chip was not the one written, and writes the image again after a silent run (`host/run_cmsisnn_all.sh`). For `c1x1` the driver's three runs of about 180 s each were silent, and one manual run then passed 8 tests (`logs/cmsisnn/c1x1.txt`, `logs/cmsisnn/summary.txt`). The cause is not found.

## CMSIS-NN unit tests

### CMSIS-NN unit-test images run once and then do not start. Why?

Cause not found. `dw3` and `grouped` passed in the driver's first pass (3 of 3 runs each) and then failed to start in later attempts (`logs/cmsisnn/summary.txt`). A halted core showed CFSR 0x100 (instruction bus error) before `main`; that reading was seen and not saved. Suspected: these images put the 40 kB heap and the 24 kB stack at the start of data RAM, where the boot loader keeps its own stack and code, so RAM left changed by an earlier image breaks the next start. A link with data and bss first has not been tried. The command-protocol images and the two example test programs, which place the heap and stack after data and bss, started in each of their 3 logged runs.

## Example tests and person detection

### `person_detection_test.cc` fails to link: `.bss` does not fit

Use the command-protocol person image (`build.sh person ref`). The unedited test's 136 kB static arena makes `.bss` 0x221cc bytes against the 96 kB (0x18000) of data RAM: `LINK FAILED, .bss 0x221cc` in `logs/size.txt`. The command-protocol image puts a 112 kB arena across data RAM and SRAM3 (SRAM3 is behind a bus switch; the switch order is in `ports/mlperf-tiny-tflm/README.md`).

### `tools/preflight_image.py` prints `REFUSE: do not flash this image to this board` for the person image

Do not flash it. The log keeps the refusal and not the reasons (`logs/preflight.txt`). The same check refuses the MLPerf visual-wake-words image for spanning both flash banks and counting SRAM3 twice (`ports/mlperf-tiny-tflm/README.md`); whether those are this image's reasons is not recorded.

### `hello_world_test.cc` faults with CFSR 0x9200 and the stack pointer below RAM

Build it with `STACK=90112 OUT=out ports/tflm-examples/build.sh utest-hello ref`. The fault was seen and not saved. The image that passed in 3 of 3 runs was built with an 88 kB stack (`logs/utest-hello-run.txt`; the build command was not saved). The example's profiler is suspected of holding its events on the stack; that was not checked.

## Mac and board numbers differ

### The arena used on the Mac is larger than on the board. Is something wrong?

No. The Mac build has 8-byte pointers and the chip 4-byte ones. The Mac used 1.2, 1.2, 9.7 and 7.2 kB for the four models and the chip 768 B, 708 B, 8.3 kB and 6.6 kB (`logs/mac-vs-mac-dry-run.json`, `logs/run-ref-1.json`).

## Mistakes to avoid

- Do not write with `flash.sh` (it passes `-r 1 -u`); use the start sequence in the README.
- Do not flash an image whose preflight check printed `REFUSE`.
