# Do TensorFlow Lite Micro's example programs and Arm's CMSIS-NN unit tests run on the LP-AM13E230?

The examples do. On one LP-AM13E230 the TFLM hello_world and micro_speech models answered 23 of 23 checks against the same app built for the Mac in each of 3 runs with reference kernels and 3 with CMSIS-NN kernels, and the examples' own unedited test programs printed their pass lines in 3 of 3 runs. Four of 12 CMSIS-NN unit-test images ran and passed; the other 8 were not run. The person-detection image was built and not flashed. **Status: runs (partial).** License: Apache-2.0 (TFLM, CMSIS-NN), MIT (Unity).

Terms: [vocab](../../docs/vocab.md), [this port's FAQ](FAQ.md). The **arena** is the memory block TFLM uses for tensors. **DWT** is the Cortex-M cycle counter. **SRAM3** is an extra 32 kB RAM block behind the 96 kB data RAM. **CMSIS-NN** is Arm's kernel library for neural networks. **Reference kernels** are TFLM's plain C kernels. **Unity** is the C test framework Arm's unit tests use. 1 kB = 1,024 bytes.

Contents: [Results on the board](#results-on-the-board-2026-12-08), [The examples' own tests](#the-examples-own-tests), [CMSIS-NN unit tests](#cmsis-nn-unit-tests), [Person detection](#person-detection), [Sizes](#sizes-linker-map--os), [Build and run](#build-and-run), [If you see this](#if-you-see-this), [Where these facts come from](#where-these-facts-come-from), [Limits](#limits), [Next step](#next-step).

## Results on the board (2026-12-08)

`host/run_examples.py` sends each input to the board and to the Mac build of the same `board/app.cc`, compares every reply, and times one `Invoke()` with the DWT counter divided by 200 MHz. Each time is the median over 20 repeats of each input (one model run per frame, 49 frames per clip for the preprocessor), and the 3 runs agree to 0.1 percent. A fit of the DWT counter against the Mac's clock over 329 s (162 points) gave 199,995,162 ticks per second, 24 ppm below 200 MHz, so the microsecond figures need no correction.

| Model | Reference kernels | CMSIS-NN kernels | Arena used on the chip | Model in flash |
|---|---|---|---|---|
| hello_world float, one Invoke | 32.1 us | 31.8 us | 768 B (864 B CMSIS-NN) | 3.1 kB |
| hello_world int8 | 41.9 us | 25.8 us | 708 B (804 B CMSIS-NN) | 2.6 kB |
| micro_speech audio preprocessor, one 30 ms window | 752.5 us | 750.8 us | 8.3 kB | 8.6 kB |
| micro_speech keyword model (49 x 40 features) | 36,828.9 us | 10,620.9 us | 6.6 kB (6.7 kB CMSIS-NN) | 18.4 kB |

The four arenas were set to 3, 3, 32 and 32 kB. The Mac build uses 8-byte pointers and the chip 4-byte ones, so the Mac needs more arena (1.2, 1.2, 9.7 and 7.2 kB used, `logs/mac-vs-mac-dry-run.json`); the table shows the chip. The keyword model took 7.37M cycles with reference kernels and 2.12M with CMSIS-NN, 3.5 times fewer.

Each run makes 23 checks, and all 23 passed in each of the 6 runs:

- 260 float inputs equal the Mac's output within 1e-6 (47 of the 260 are bit-equal) and 256 int8 inputs are exactly equal.
- The four golden inputs of each model are within 0.05 of sin, the limit the example's own test uses. Over the full sweep the largest distance from sin is 0.0501 (float) and 0.118 (int8); the example tests only its four golden points.
- The 49-window feature vectors of 4 one-second clips and 2 thirty-millisecond clips equal the Mac's, and the first windows equal the vectors written in `micro_speech_test.cc`.
- The keyword scores equal the Mac's, and the labels are no, yes, silence, silence, as the example expects.

Logs: `logs/run-ref-N.json` and `.log`, `logs/run-cmsis-N.json` and `.log` (N = 1 to 3), `logs/run-cmsis-clock.json`.

Expectation written before measuring (`EXPECTATION.txt`): hello_world's 32 and 42 us fell in the 20 to 60 us range, and the preprocessor's 0.75 ms fell in 0.3 to 1 ms. The keyword model took 36.8 ms with reference kernels and 10.6 ms with CMSIS-NN against an expected 1 to 3 ms; the estimate was low by a factor of 10 because it left out the model's 49 x 40 convolution layer.

## The examples' own tests

`hello_world_test.cc` and `micro_speech_test.cc` run unedited, with `main` renamed by `-Dmain=upstream_main`; the board runs the program once each time the host sends `g`.

| Test | Result | Log |
|---|---|---|
| `hello_world_test.cc` | `~~~ALL TESTS PASSED~~~` in 3 of 3 runs; the profiler reports FULLY_CONNECTED 6,324 ticks (200 MHz clock) | `logs/utest-hello-run.txt` |
| `micro_speech_test.cc` | 6 tests passed in 3 of 3 runs; reported arena sizes 8.2 kB (preprocessor) and 6.6 kB (keyword model) | `logs/utest-speech-run.txt` |

The image that passed was built with `STACK=90112` (88 kB); that build command was not saved. With a smaller stack the test faulted (CFSR 0x9200, stack pointer below RAM); that fault was seen and not saved.

## CMSIS-NN unit tests

Arm's tests run under Unity (`host/run_cmsisnn_all.sh`). Each group is its own image, because several tests define the same test-data symbols. A group runs three times after a write and a restart.

| Image | Tests | Result |
|---|---|---|
| `grouped` | 4 | passed in 3 of 3 runs |
| `dw3` | 6 | passed in 3 of 3 runs |
| `dw8` | 7 | passed in 3 of 3 runs |
| `c1x1` | 8 | passed in 1 manual run; the driver's three runs were silent (3 times about 180 s, `logs/cmsisnn/c1x1.txt`) |

That is 25 tests. The other 8 images (small, conv16, matmul, int4, nets, cs8, c1xn, dw8opt) are built (`logs/size.txt`) and were not run. `dw3` and `grouped` passed in the driver's first pass and then failed to start in later attempts (`logs/cmsisnn/summary.txt`); see the [FAQ](FAQ.md#cmsis-nn-unit-test-images-run-once-and-then-do-not-start-why). `ds_cnn_l_s8` is not built: its test data is about 577 kB, more than the 512 kB flash (`logs/size.txt`).

## Person detection

`person_detection_test.cc` unedited does not link: its 136 kB static arena makes `.bss` 0x221cc bytes against 96 kB of data RAM (`logs/size.txt`). The command-protocol person image links with an 83.0 kB arena in the 112 kB that data RAM plus SRAM3 gives. On the Mac the model gave scores 113 against -113 for the person image and -57 against 57 for the other, 9 of 9 checks (`logs/mac-vs-mac-dry-run-person.json`). `tools/preflight_image.py` printed `REFUSE: do not flash this image to this board` for it (`logs/preflight.txt`, which does not name the image or the reasons), so the image was not flashed and nothing about person detection was measured on the board.

## Sizes (linker map, `-Os`)

`logs/size.txt`, the map's used flash and RAM_S.

| Image | Flash | Data RAM (RAM_S) |
|---|---|---|
| hello_world and micro_speech command image, reference kernels | 131.8 kB | 79.0 kB (four arenas of 3, 3, 32 and 32 kB) |
| same, CMSIS-NN kernels | 151.1 kB | 79.0 kB |
| person detection, reference | 334.7 kB | 5.7 kB plus the 112 kB arena |
| person detection, CMSIS-NN | 340.6 kB | 5.7 kB plus the 112 kB arena |
| `hello_world_test.cc` unedited | 51.5 kB | 5.4 kB |
| `micro_speech_test.cc` unedited | 289.4 kB | 35.6 kB |

The 12 CMSIS-NN unit-test images take 18.1 to 211.2 kB of flash and 65.1 to 65.7 kB of RAM_S (80.7 kB for `nets`), with a 24 kB stack and a 40 kB heap set in `build_cmsisnn_tests.sh`. The float and half-float tests are not built.

## Build and run

You need the AM13E2x SDK 26.01.00.03, TI Arm Clang 5.1.1, SysConfig and UniFlash's DSLite (`tools/frl/toolpath.py` finds them), pyserial and Pillow for the host scripts, and a Mac. The macOS and Python versions of these runs are not recorded; the probe firmware was 3.0.0.43 (`logs/recovery/openocd-attach-examination-failed.txt`). Source versions: TFLM `4bb5a53`, CMSIS-NN `18bb0fd`, Unity 2.6.1.

1. Build the board image and the Mac reference, at the terminal.

```bash
OUT=out ports/tflm-examples/build.sh runner ref
```

You should see a last line `runner ref opt=-Os flash_used=134920 ram_s_used=80909`. Use `cmsis` instead of `ref` for the CMSIS-NN image (`flash_used=154720`).

```bash
OUT=out ports/tflm-examples/build.sh host-runner
```

This writes the Mac build `out/host-runner`.

2. Back up the board first (`am13e230/AGENTS.md`), then check the image, at the terminal.

```bash
python3 tools/preflight_image.py am13e230 out/runner-ref/runner-ref.out
```

An image that passes prints `SAFE: no check fired (this is not proof; the checks are heuristic)`. Do not flash one that prints `REFUSE`.

3. Write the image and restart it, at the terminal, with the start sequence below.

4. Prove it, at the terminal.

```bash
python3 ports/tflm-examples/host/run_examples.py --port <port> --ref out/host-runner --log run1.json
```

You should see `PASS 23/23 (kernels: reference)` and four timing lines (`hello_float`, `hello_int8`, `preprocessor_frame`, `micro_speech_model`; values in the table above). Run it three times. `--clock 300` adds a five-minute clock fit and a line `clock: 329.0 s, 162 points, ... ticks/s (-24.2 ppm from 200 MHz)` (the logged fit ran 329 s).

5. Run the examples' own tests. Build with `STACK=90112 OUT=out ports/tflm-examples/build.sh utest-hello ref` (and `utest-speech ref`), write the image as in step 3, then:

```bash
python3 ports/tflm-examples/host/run_utest.py --port <port> --kind tflm --runs 3 --log utest.txt
```

You should see `run 1: PASS (ALL TESTS PASSED line)  1.0 s` for hello_world and `run 1: PASS (6 tests)  1.0 s` for micro_speech, three lines each.

6. Run the CMSIS-NN unit tests. Build each group with `OUT=out ports/tflm-examples/build_cmsisnn_tests.sh <group>` (groups are in `board/cmsisnn-groups.txt`), then:

```bash
bash ports/tflm-examples/host/run_cmsisnn_all.sh out <probe serial> <port> python3
```

It writes each image smallest first and prints lines like `grouped: run 1: PASS (4 tests, 0 failures, 0 ignored)  1.0 s` (`logs/cmsisnn/summary.txt`).

### Start sequence for writes

Steps 3 and 4 are the sequence the CMSIS-NN driver used for every write of 2026-12-08 (`host/run_cmsisnn_all.sh`). Steps 1, 2 and 5 are checks and set-up around it.

1. Before any write, read flash word 0 with DSLite (it answers, equal to the backup's) and check the console is idle.
2. Make the connection file: `sed "s/{SERIAL}/<probe serial>/" tools/frl/ccxml/am13e230_xds110.ccxml > am13e230.ccxml`.
3. Write without reset flags: `<UniFlash>/dslite.sh flash -c am13e230.ccxml -f -v <image.out>`. Require `Program verification successful`; on `Memory write failed` write again, up to 3 times.
4. Restart: `xds110reset -a toggle -d 100 -s <probe serial>`, wait 1.5 s, then run the host script.
5. To look at a silent image, use OpenOCD `halt` and read PC, SP and CFSR; the core stays halted until the next reset.

`flash.sh` passes `-r 1 -u` to DSLite. Those flags were in use when the board locked up on 2026-12-07 (see the [FAQ](FAQ.md#error--614-after-a-write-and-every-connect-fails)), so write with the sequence above instead. The script stops with that message unless `FRL_FLASH_WITH_RESET=1` is set.

## If you see this

- `Error -614` after a write, and every connect fails: power-cycle the board and read the [FAQ entry](FAQ.md#error--614-after-a-write-and-every-connect-fails).
- `Memory write failed` during a DSLite write: write again ([FAQ](FAQ.md#memory-write-failed-during-a-dslite-write)).
- `person_detection_test.cc` fails to link with `.bss` not fitting RAM: use the command-protocol person image ([FAQ](FAQ.md#person_detection_testcc-fails-to-link-bss-does-not-fit)).
- `hello_world_test.cc` faults with CFSR 0x9200: build with `STACK=90112` ([FAQ](FAQ.md#hello_world_testcc-faults-with-cfsr-0x9200-and-the-stack-pointer-below-ram)).

## What is here

| Path | What |
|---|---|
| `build.sh <runner\|person\|utest-hello\|utest-speech\|utest-person\|host-runner\|host-person> <ref\|cmsis>` | Builds one image, or the Mac build of the same app |
| `build_cmsisnn_tests.sh <group>` | One group of CMSIS-NN unit tests as an image |
| `flash.sh <image.out>` | DSLite write and verify with `-r 1 -u` (see above) |
| `board/app.cc` | The command loop (the same file on the board and the Mac); `uart_io.cc` is the UART layer, `host_io.cc` the Mac layer, `tflm.syscfg` the clock and UART (2 Mbaud) |
| `host/run_examples.py` | Drives the board and the Mac app with the same inputs and compares |
| `host/run_utest.py` | Runs a `utest-*` or CMSIS-NN image and reads its verdict |
| `host/gen_unity_runner.py` | Writes the Unity runner that replaces Arm's Ruby generator |
| `host/wait_for_debug.tcl` | OpenOCD wait-for-debug halt for a chip held out of the debugger |
| `logs/` | Run logs, `size.txt`, `preflight.txt`, `recovery/` |
| `AGENTS.md`, `FAQ.md`, `EXPECTATION.txt`, `RESULTS-ROWS.csv`, `PORT-ENTRY.json` | Assistant notes, errors, the expectation written before measuring, rows, registry entry |

Upstream code is in `third-party/tflite-micro-examples/`, `third-party/cmsis-nn-tests/` and the existing `third-party/tflite-micro/` and `third-party/cmsis-nn/`. No upstream source is edited. The command-protocol images and the Mac app are built from the same `board/app.cc`; the micro_speech signal-library sources are in `third-party/tflite-micro-examples/signal/src/`.

## Where these facts come from

Results run 2026-12-08; sizes built 2026-12-07 (`RESULTS-ROWS.csv`). Versions as in Build and run. The numbers are in `logs/` (each named above) and `RESULTS-ROWS.csv`. The board's notes are `am13e230/AGENTS.md` and `am13e230/FAQ.md`; the lockup record is `am13e230/bench/logs/recovery-2026-12-08/README.md`. This port: `AGENTS.md`, `FAQ.md`.

## Limits

One board. 8 of 12 CMSIS-NN unit-test images were not run, and the 4 that ran did not start on every attempt. Person detection was not flashed. Not measured: other optimization levels and power.

## Next step

Rerun `dw3` and `grouped` a few times with and without the heap and stack moved after data and bss (the placement suspected in the [FAQ](FAQ.md#cmsis-nn-unit-test-images-run-once-and-then-do-not-start-why)), then run the 8 remaining images.
