# AI assistant notes: TFLM examples and CMSIS-NN unit tests on the LP-AM13E230

Terms: [docs/vocab.md](../../docs/vocab.md), [FAQ](FAQ.md). Each line comes from a run or a build file; the log is named.

- Build the image with `OUT=out ports/tflm-examples/build.sh runner ref`; the last line is `runner ref opt=-Os flash_used=134920 ram_s_used=80909` (`logs/size.txt`).
- Write with DSLite without reset flags, then `xds110reset -a toggle -d 100 -s <probe serial>` and wait 1.5 s; the 2026-12-08 CMSIS-NN writes all used this (`host/run_cmsisnn_all.sh`).
- `flash.sh` passes `-r 1 -u`, the flags in use when the board locked up on 2026-12-07 (`am13e230/FAQ.md`). Do not use it for writes.
- Run `python3 tools/preflight_image.py am13e230 <image.out>` before a write; it printed `REFUSE: do not flash this image to this board` for the person image (`logs/preflight.txt`).
- The check `host/run_examples.py` ends `PASS 23/23 (kernels: reference)` or `PASS 23/23 (kernels: cmsis-nn)` (`logs/run-ref-1.log`, `logs/run-cmsis-1.log`).
- Float outputs equal the Mac's within 1e-6 for 260 of 260 inputs and bit-for-bit for 47 of 260; int8 outputs are exactly equal for 256 of 256 (`logs/run-ref-1.json`).
- One `Invoke()` takes 32.1 us (hello float), 41.9 us (int8), 752.5 us (preprocessor window) and 36,828.9 us (keyword model) with reference kernels; the keyword model takes 10,620.9 us with CMSIS-NN (`logs/run-ref-1.log`, `logs/run-cmsis-1.log`).
- The core clock measured 24.2 ppm below 200 MHz over 329 s (`logs/run-cmsis-clock.log`).
- The chip's arena used is 768 B, 708 B, 8.3 kB and 6.6 kB for the four models; the Mac's is larger (1.2, 1.2, 9.7 and 7.2 kB) (`logs/run-ref-1.json`, `logs/mac-vs-mac-dry-run.json`).
- The examples' own test programs pass: `hello_world_test.cc` prints `~~~ALL TESTS PASSED~~~` and `micro_speech_test.cc` passes 6 tests, 3 of 3 runs each (`logs/utest-hello-run.txt`, `logs/utest-speech-run.txt`).
- Each CMSIS-NN test group is its own image because tests define the same data symbols (`board/cmsisnn-groups.txt`).
- CMSIS-NN groups run: `grouped` 4, `dw3` 6, `dw8` 7 tests in 3 of 3 runs each; `c1x1` 8 tests in 1 manual run (`logs/cmsisnn/summary.txt`).
- `dw3` and `grouped` passed first and then failed to start in later attempts (`logs/cmsisnn/summary.txt`).
- `person_detection_test.cc` unedited does not link: `.bss` 0x221cc against RAM_S 0x18000 (`logs/size.txt`).
- Probe firmware 3.0.0.43 and OpenOCD 0.12.0+dev (2026-10-18) were in use for the attach failure log (`logs/recovery/openocd-attach-examination-failed.txt`).
