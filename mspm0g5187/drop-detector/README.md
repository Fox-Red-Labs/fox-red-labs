# Drop detector: can the LP-MSPM0G5187 tell a real drop from a set-down by timing the free fall?

With a BOOSTXL-EDUMKII accelerometer on the LP-MSPM0G5187, 7 of 9 events in one 60 s record were called drops and 2 short falls were called hits, replayed through the gate on the Mac. An earlier record gave no events and the cause is not known. The gate has not run on the board. The impact half is not measured (the sensor stops at plus or minus 2 g), and no trained drop classifier exists.

Status: Could work. In progress: nothing has run end to end. The gate logic, the flash journal and the replay tools pass their host tests. The firmware ran on the LaunchPad with a simulated sensor, and the analog-sensor capture ran on the board for two 60 s records. The gate itself ran on the Mac from those records, not on the board. Not run: a trained classifier, the real ADXL366 and ADXL371 sensors, Bluetooth, current.

![Two LaunchPad boards stacked, held by a hand above a cloth before a drop](../../site/media/drop-detector-bench.jpg)

Terms: [vocab](../../docs/vocab.md). A drop here is a fall long enough to match a stored height (8.0 to 12.0 in), followed by an impact. A hit is an impact with a short or no fall. NPU is the chip's neural processing unit. 1 kB = 1,024 bytes. Experiment page: [the write-up](../../docs/experiments/2026-12-08-mspm0g5187-drop-detector.md).

## The board

| Part | What | Where read |
|---|---|---|
| LP-MSPM0G5187 | MSPM0G5187 (Cortex-M0+, NPU), 80 MHz maximum clock, 128 kB flash | [../README.md](../README.md) |
| BOOSTXL-EDUMKII | Kionix KXTC9-2050 analog accelerometer, plus or minus 2 g, 660 mV per g, 50 Hz bandwidth | Its user guide (SLAU599B) and the KXTC9 data sheet |
| Pins | X on J3 pin 23 (PB14), Y on J3 pin 24 (PB15), Z on J3 pin 25 (PB16), read by the 12-bit ADC at 100 Hz | `capture/build_analog.sh` and `main_analog.c` |
| Not on the board | The ADXL366 (low g) and ADXL371 (high g) accelerometers the gate is written for. Their SPI driver is not in this folder | |

Hardware used, and every drop test found by file: see the [experiment page](../../docs/experiments/2026-12-08-mspm0g5187-drop-detector.md). Two recorded sessions (about 10 drop events) and three phone clips (5 drops filmed).

## Ten-minute path

Not a ten-minute path yet: nothing here has run end to end from a clean checkout on a board. The path that ran is the host path, then a record.

1. On the Mac, in a terminal at the repository root, run the host tests:

```bash
bash mspm0g5187/drop-detector/tests/run.sh
```

You should see `ALL DROP DETECTOR HOST TESTS OK`. It builds the core with `cc`, runs 9 Python tests that compare the C gate with the Python replay, and replays the two recorded traces.

2. Replay a trace and read the events:

```bash
python3 mspm0g5187/drop-detector/replay/replay_gate.py mspm0g5187/drop-detector/traces/run2.bin --out /tmp/dd-run2 --height-in 12
```

You should see a line with `"samples": 6000` and nine events, seven with `"cls_name": "drop"`.

## Build the images

```bash
FRL_REPO=$PWD bash mspm0g5187/drop-detector/capture/build_analog.sh
```

Builds the capture image for the EDUMKII sensor (8.5 kB of code, 0.5 kB of RAM when it was built on 2026-11-07). `launchpad/build.sh` builds the console image with a simulated sensor (`SIM FALL <ms> <g>`, `GET STATE`, `SET HEIGHT`). Both need the MSPM0 SDK 2.11.00.07, SysConfig 1.28 and TI Arm Clang 5.1.1.LTS. Neither build was repeated from this folder layout; the sources moved here after the runs. Flashing and recording are not scripted here: flash with DSLite, then run `replay/capture_real.py --port <the LaunchPad kit's console port> --seconds 30 --record 1 --out traces/run1.bin`.

## What was measured

All rows are in `data/results/mspm0g5187.csv`. The sensor was the EDUMKII's, the NPU model was TI's fall-detection example (a stand-in), and timing inputs were synthetic.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| 256-point q15 FFT | 2.17 ms | 32 MHz, SDK example, -O2, 69.5k cycles | measured | `mspm0g5187/fft256/q15-32mhz-sdk-example` |
| NPU inference, stand-in model | 1.43 ms at 80 MHz, 3.18 ms at 32 MHz | TI's fall-detection model, synthetic input; 2.1 times the 0.67 ms in the SDK's README, cause not found | measured | `mspm0g5187/dd_npu_inference_ms/fall-model-standin-80mhz` |
| NPU re-init after a STANDBY1 wake | 20.6 us | 32 MHz, 20 wakes; the NPU was not ready without it | measured | `mspm0g5187/dd_npu_reinit_us/after-standby1-wake-32mhz` |
| SRAM kept through STANDBY1 | 0 wrong words of 29.7 kB | 50 wakes; the first 2 kB and the stack were not tested | measured | `mspm0g5187/dd_standby_sram_wrong_words/50-wakes-30kb-32mhz` |
| SPI after a STANDBY1 wake | 320 of 320 transfers lost untouched, 0 of 320 with save and restore | internal loopback | measured | `mspm0g5187/dd_standby_spi_wrong_transfers/` |
| Gate on a real record, 12 in | 7 drops, 2 hits of 9 events | plus or minus 2 g sensor, replayed on the Mac | measured | `mspm0g5187/dd_gate_events/run2-drop` |
| Gate on the hung record | 0 events | stack tilted, cause not established | measured | `mspm0g5187/dd_gate_events/run1-edumkii-freefall` |
| Current in STANDBY1 | Nothing measured | no meter | waiting | `mspm0g5187/dd_standby_current_ua/` |

## If you see this

- If the console prints `ERR HEIGHT 8.0 to 12.0 inches`, the height setting is outside the stored range. Use `SET HEIGHT 10`.
- If a record shows no events although you dropped the boards, the gate needs three samples in a row with every axis inside plus or minus 0.4 g. The first record (stack hung from a cord, tilted at rest) showed none, and the cause was not established; a swing, the tilt and the sensor's 50 Hz filter are the suspects. Hold the stack flat, LCD up, for the first second.
- If the NPU never finishes after a wake from STANDBY1, call the NPU re-init first. Without it, one inference did not finish in 100 ms.

More faults are in the [LP-MSPM0G5187 FAQ](../FAQ.md).

## Files

| Folder | What is in it |
|---|---|
| `core/` | The gate (`dd_core.c`, free-fall time plus impact), the flash journal (`dd_store.c`), constants (`dd_config.h`). No hardware calls; builds with plain `cc` |
| `launchpad/` | Console image with a simulated sensor: `main.c`, `dd_hal_lp5187.c`, `build.sh`. `logs/lp5187-sim-run3.txt` is a console session on the board |
| `capture/` | EDUMKII capture image (`main_analog.c`, `dd_capture.c`, `dd_gate_samples.c`) and `build_analog.sh` |
| `replay/` | `capture_real.py` records from the serial port; `replay_gate.py` runs the gate on a record; `test_replay_gate.py` checks it against the C |
| `traces/` | The two real records `run1.bin`, `run2.bin`, their capture notes, the gate's events as JSON, and two plots |
| `bench/` | The four timing tests (FFT, NPU, STANDBY1 SRAM, SPI after wake) with their result words in `bench/logs/` |
| `tests/` | `run.sh` and the C host tests |

Not here: the ADXL366 and ADXL371 drivers and the Bluetooth advertising code, because neither has run on a sensor or a radio. The console log in `logs/` prints `board bluetooth` because it was recorded before the board name was changed to `launchpad`.

## Where these facts come from

Checked 2026-12-08 on an Intel Mac, macOS 15.7: the host tests (`tests/run.sh`) and the trace replay. Recorded on the bench 2026-11-06 and 2026-11-07: MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0 (the notebook validated 1.26.3), DSLite 9.6 and OpenOCD on the onboard XDS110 probe. Data: `data/results/mspm0g5187.csv` rows `dd_*`, `fft256`. Folder notes: [AGENTS.md](../AGENTS.md) and [FAQ.md](../FAQ.md) of the board.
