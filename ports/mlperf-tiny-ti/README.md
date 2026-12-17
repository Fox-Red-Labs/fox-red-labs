# MLPerf Tiny on the LP-MSPM33C321A and LP-MSPM0G5187: all four models run on the Cortex-M33

The LP-MSPM33C321A runs one keyword-spotting inference in 75.3 ms (unverified) and gets 90.1 percent of the official 1,000 clips right (unverified), driven by the MLCommons runner in 3 of 3 runs. **Status: partial.** The LP-MSPM0G5187 has not run, and two models have no score on a board. Result not verified by MLCommons Association; no number on this page is an MLPerf result.

| LP-MSPM33C321A, 160 MHz, CMSIS-NN | One inference (unverified) | Expected | Score on the board (unverified) | Result lines equal to the Mac build's |
|---|--:|--:|---|--:|
| Keyword spotting | 75.3 ms | 55 to 80 ms | 90.1 percent, 1,000 clips, 3 runs | 1,000 of 1,000 in each run |
| Image classification | 326 ms | 230 to 330 ms | 86.5 percent, 200 images, 1 run | 200 of 200 |
| Anomaly detection | 5.51 ms | 4.4 to 6.5 ms | none: 2 of 248 recordings sent | 392 of 392 |
| Visual wake words | 236 ms | 160 to 250 ms | none: 100 of 1,000 images sent, all with a person | 100 of 100 |

Each time is the runner's median of 5 windows, the same to 0.01 ms in 3 runs (`logs/board-m33-*-perf.txt`, `logs/board-m33-*-acc.txt`). The first 100 visual wake words files are all of one class, so the runner's 77.0 percent on them is the share of people found, not the benchmark's score.

## Scores on the Mac and image sizes

| Model | Score on a Mac build | Target | LP-MSPM33C321A image | LP-MSPM0G5187 image |
|---|---|---|---|---|
| Keyword spotting | 90.1 percent, official 1,000 clips | 90 | 144.5 kB | 66.0 kB on the NPU, 110.3 kB on the plain core |
| Image classification | 86.5 percent, 200 images | 85 | 188.1 kB | not built, too large |
| Visual wake words | 85.0 percent, 1,000 stand-in images | 80 | 417.4 kB | not built, too large |
| Anomaly detection | AUC 0.862, 248 recordings | 0.85 | 362.4 kB | not built, too large |

Scores: `logs/host-acc-*.txt`. Sizes: `logs/size-*.txt`. Input sources, RAM and expected values: [RESULTS.md](RESULTS.md).

Terms: [vocab](../../docs/vocab.md). Board FAQs: [LP-MSPM33C321A](../../mspm33c321a/FAQ.md), [LP-MSPM0G5187](../../mspm0g5187/FAQ.md). The **runner** is the MLCommons host program that sends inputs over a serial port and scores the replies. The **device API** is the set of `th_` functions a board implements for it. **TFLM** is TensorFlow Lite Micro, and the **arena** is the memory block it uses for tensors. **CMSIS-NN** is Arm's kernel library for neural networks; **reference kernels** are TFLM's plain C ones. The **NPU** is the LP-MSPM0G5187's neural processing unit. **AUC** is the area under the ROC curve. A **window** is one timed batch of inferences. The **closed division** is the benchmark's strict class, with a fixed model and a quality bar; the **open division** allows other models and reports accuracy without a bar. 1 kB = 1,024 bytes.

## How it works

`src/th_tflm.cc` implements the device API once, for all four models. A board supplies four functions (`src/mlp_port.h`): set up, get a byte, put a byte, read microseconds. The same file builds for the Mac, where `host/run_runner.py` gives the runner a pseudo-terminal.

The runner's own files are not edited. The wrapper replaces its USB device scan with one named port, and can set the window size and an input limit in a copy of its test script.

| File | What it does |
|---|---|
| `boards/mspm33c321a/`, `boards/mspm0g5187/` | Board files and `build.sh`: 160 and 80 MHz, console on PA10 and PA11 at 115200 baud |
| `boards/host/`, `host/build_vdut.sh` | The Mac build, one program per model |
| `host/run_runner.py` | Points the runner at one serial port or at a Mac build |
| `host/make_datasets.py` | Builds the inputs for the three models whose official files are not published |
| `tests/` | 7 tests of the layer, and a check of every result line against a second program |

## What the board run checked

`host/board_session.sh` flashes each image, then runs performance mode 3 times and accuracy mode. The visual wake words image was written another way (last section) and run with the same commands. `host/board_summary.py` compares each accuracy line with the Mac build's line for the same input. The Mac build uses the reference kernels and the board uses CMSIS-NN, so equal lines also compare the two kernel sets, to the third decimal the runner prints. The runner reported no error in any run.

## Host checks

- **Accuracy mode:** the scores in the table above, the same in every run: 4 for keyword spotting, 2 for each other model.
- **Performance mode:** 5 windows, a median and no runner error for each model (`logs/host-perf-*.txt`).
- **Result lines:** every one equals a second program's on the same TFLM sources: 1,000, 200, 1,000 and 48,608 lines (`logs/host-bitexact-*.txt`).
- **Layer tests:** 7 of 7 pass (`logs/host-unit-test.txt`).
- **The NPU's keyword model:** 897 of the official 1,000 clips, 3 short of the closed-division bar (`logs/host-npu-models-kws01.txt`).

## What a first row still needs

The rules are the vendored copy, `third-party/mlperf-tiny/MLPerfTiny_Rules.adoc`: version 1.2, marked "not yet final".

| Need | What closes it |
|---|---|
| Performance mode on a board: 5 windows, at least 10 s together, each answered within 30 s | Set the window size with `--infer`. For 10 s a window: about 535 on the NPU at its earlier 18.70 ms ([measured](../../mspm0g5187/mlperf-tiny/README.md)), 133 on the LP-MSPM33C321A for keyword spotting (computed from 75.3 ms). Done there for all four models |
| Accuracy mode on a board, same firmware | Done on the LP-MSPM33C321A for keyword spotting and image classification. The other two need time: at 115200 baud the input bytes alone take 80 minutes for visual wake words and 6 hours for anomaly detection (computed) |
| Closed-division quality on the NPU | A quantization that clears 90 percent using only the benchmark's calibration data. The open division has no bar |
| A free console on the LP-MSPM0G5187 | Take any loop wire off J4 pins 33 and 34 (PA11, PA10) and fit the J101 shunts |
| A submitter | MLCommons takes results for review from its members and test partners |
| Submission files | `run_runner.py` leaves `log.txt`, `results.txt` and `results.json`. The vendor name still reads `unspecified` |

The rules accept a single benchmark. The LP-MSPM0G5187 can hold only keyword spotting. Anomaly detection and visual wake words are 270.5 and 325.5 kB against 128 kB of flash. Image classification needs 54 kB of arena (53.7 kB used on the LP-AM13E230) against 32 kB of RAM.

**Publishing a board number outside a round.** Put "unverified" beside each score and add "Result not verified by MLCommons Association." (`logs/rules-unverified-wording.txt`). MLPerf is a trademark of MLCommons.

## What this does not show

- Energy. Energy mode was not built.
- Anything on the LP-MSPM0G5187, or a visual wake words or anomaly-detection score on a board.
- More than one board, or image classification accuracy in more than one run.
- The visual wake words score on the benchmark's own images.

## Reproduce

Run from the repository root. Nothing in this block touches a board. The `pip` and `git clone` lines need a network.

```bash
W=$PWD/ports/mlperf-tiny-ti/out-work
bash ports/mlperf-tiny-ti/host/build_vdut.sh $W/vdut
python3 ports/mlperf-tiny-ti/tests/test_layer.py $W/vdut
python3 -m venv $W/venv && $W/venv/bin/pip install pyserial pyyaml numpy scikit-learn matplotlib pyusb
git clone --depth 1 --filter=blob:none --sparse https://github.com/eembc/energyrunner.git $W/eembc-energyrunner
git -C $W/eembc-energyrunner sparse-checkout set datasets
$W/venv/bin/python ports/mlperf-tiny-ti/host/run_runner.py --vdut $W/vdut/vdut-kws --mode a \
    --data $W/eembc-energyrunner/datasets --out $W/runs/kws-a
ports/mlperf-tiny-ti/boards/mspm33c321a/build.sh kws cmsis
ports/mlperf-tiny-ti/boards/mspm0g5187/build.sh ref
```

You should see `Ran 7 tests` and `OK`, then `Top 1% = 90.1` and a `RUNNER` line with an empty `errors` list, then one size line per build. For other models, replace `kws` with `ad`, `ic` or `vww`.

## FAQ

**The NPU keyword model gets 897 of the official 1,000 clips, 3 short of 90 percent.** Cause not known. A clip set rebuilt with the benchmark's script gives the same 897, and two versions made with quantization-aware training get 888 and 881 (`logs/host-npu-models-kws01.txt`). The benchmark's own int8 model on TFLM clears the bar.

**`WARNING: Failed to get name.` appears once at the start.** The runner retries and carries on. The start-up text ends with `m-ready`, which the runner reads as the first reply (`logs/host-name-retry.txt`).

**`ERROR 2 - loop exited before 10 seconds elapsed.`** The windows are too short. Raise `--infer`.

**`No response to command infer`.** One window took longer than the runner's 30 s limit. Lower `--infer`.

**`e-[AllocateTensors failed, arena N]`.** The arena is too small for this model on this core. Pass a larger arena in bytes as the last argument of `build.sh`.

**`LINK FAILED kws cmsis` on the LP-MSPM0G5187.** CMSIS-NN does not fit that chip's 128 kB of flash (`logs/link-g5187-kws-cmsis.txt`). Build `ref`.

**`FRL-E033` while flashing the visual wake words image.** OpenOCD stopped answering during the write and the board could not be reached afterwards. The recovery in the board's [FAQ](../../mspm33c321a/FAQ.md) brought it back, and the CCStudio script in the last section then wrote the same image (`logs/board-m33-flash-record.txt`).

**The LP-MSPM0G5187's console is silent.** Check for a loop wire on J4 pins 33 and 34, and for missing J101 shunts.

## Next

Run keyword spotting on the LP-MSPM0G5187, then all 1,000 visual wake words images on the LP-MSPM33C321A.

## Run it on the LP-MSPM33C321A

Back up the board first and restore it after ([its guide](../../mspm33c321a/AGENTS.md)). `xdsdfu -e`, in CCStudio's `ccs_base/common/uscif/xds110` folder, prints the probe serial. The script needs the Python environment and datasets from "Reproduce" and the image from `build.sh kws cmsis`. From the repository root:

```bash
W=$PWD/ports/mlperf-tiny-ti/out-work
bash ports/mlperf-tiny-ti/host/board_session.sh <probe serial> $W/eembc-energyrunner/datasets $W/board-runs kws
```

You should see three lines with `Median throughput is     13.282 inf./sec.`, three with `Top 1% = 90.1`, and `SESSION DONE`. For `ic` and `ad`, build the inputs with `host/make_datasets.py` and pass that folder.

**Visual wake words.** Do not flash it with `frl` (see the FAQ above). `<ccxml>` is the connection file `mspm33c321a/MSPM33C321A_<serial>.ccxml` that step 2 of the board's [README](../../mspm33c321a/README.md) writes. `load` erases only the sectors the file covers. `prep_vww.py` downloads the 1,000 listed COCO images.

```bash
W=$PWD/ports/mlperf-tiny-ti/out-work
ports/mlperf-tiny-ti/boards/mspm33c321a/build.sh vww cmsis
$W/venv/bin/pip install pillow
$W/venv/bin/python ports/mlperf-tiny-tflm/host/prep_vww.py third-party/mlperf-tiny/benchmark/training/visual_wake_words/trained_models/vww_96_int8.tflite $W/vww-in
$W/venv/bin/python ports/mlperf-tiny-ti/host/make_datasets.py vww --vww-npz $W/vww-in/vww.npz --out $W/datasets
<TI Arm Clang>/bin/tiarmobjcopy -O binary $W/m33/vww-cmsis/vww-cmsis.out $W/vww.bin
<CCStudio>/ccs/scripting/run.sh $PWD/ports/mcuboot-mspm33/host/ccs.js <ccxml> load 0x10000000 $W/vww.bin
<CCStudio>/ccs/ccs_base/common/uscif/xds110/xds110reset -s <probe serial>
$W/venv/bin/python ports/mlperf-tiny-ti/host/run_runner.py --port <serial port> --mode p --infer 70 --data $W/datasets --out $W/board-runs/vww-p-1
$W/venv/bin/python ports/mlperf-tiny-ti/host/run_runner.py --port <serial port> --mode a --limit 100 --data $W/datasets --out $W/board-runs/vww-a-1
```

You should see `loaded 427392 bytes`, then `Median throughput is      4.246 inf./sec.`, then `Top 1% = 77.0` and `AUC = nan`. Neither is a score: all 100 images contain a person.

## Versions and license

TI Arm Clang 5.1.1.LTS `-Os`, MSPM33 SDK 1.04.00.00, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TFLM `4bb5a53`, CMSIS-NN `18bb0fd`, mlcommons/tiny `4addd0f`. Checked 2026-12-15 on a Mac (Apple silicon, macOS 26). Files here are BSD-3-Clause; TFLM, CMSIS-NN and mlcommons/tiny are Apache-2.0.
