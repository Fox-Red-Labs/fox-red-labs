<!-- experiment
id: E363
board: LP-MSPM0G5187
date: 2026-12-08
status: waiting
reached: run
line: On the LP-MSPM0G5187 with an accelerometer BoosterPack, in one record of nine falls onto cloth a free-fall timer called 7 events drops and 2 hits, replayed on the Mac, not run on the board; an earlier record gave no events, cause not known; the sensor stops at 2 g so no impact was measured, and the trained drop classifier does not exist.
stop: none
-->
# Can the LP-MSPM0G5187 tell a real drop from a set-down by timing the free fall?

**Short answer.** Partly. In one real record, dropped onto thin cloth, 7 of 9 events were called drops (free fall 250 to 480 ms) and 2 were called hits (free fall 80 and 40 ms). An earlier record, with the boards hung from a cord, gave no events, and the cause is not established. The rule ran on the Mac from the recorded stream, not on the board. The impact half is not measured, because the BoosterPack's sensor reads only plus or minus 2 g. No trained drop classifier exists yet.

![Two LaunchPad boards stacked, held above a cloth before a drop](../../site/media/drop-detector-bench.jpg)

Terms: [vocab](../vocab.md) (NPU, FFT, STANDBY1). Code and tests: [mspm0g5187/drop-detector](../../mspm0g5187/drop-detector/README.md). Errors and fixes: [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md). Checked 2026-12-08 on an Intel Mac, macOS 15.7 (host tests and replay). Recorded 2026-11-06 and 2026-11-07 with the MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, DSLite 9.6 and OpenOCD on the board's own probe. 1 kB = 1,024 bytes.

**Question.** A box that is dropped should be flagged, and a box set down firmly should not. A fall from 8 to 12 in lasts 203 to 249 ms, so the time spent in free fall separates the two. Can a small chip time it on a cheap accelerometer, report it, and keep the report through a power cut?

**Vendor position.** TI ships a human-fall example for the chip, `fall_detection_ai_npu`, which classifies a 3-axis window on the NPU. It has no drop-height rule and no impact-versus-set-down logic. The model used for timing here is that example's model, as a stand-in.

**What the gate does.** Free fall is three samples in a row with every axis inside plus or minus 0.4 g (30 ms at 100 Hz). The gate then times the fall until the impact. A fall of at least 90 percent of the fall time for the stored height (10 in: 227 ms, so at least 204 ms) followed by an impact is a drop. An impact with a shorter fall, or none, is a hit. The height is a stored setting from 8.0 to 12.0 in. Each event prints one `$FD` line and latches an LED, and the event id, drop count and setting are written to a two-sector flash journal before the line goes out.

**What was tried.**

- **Host tests.** The gate and the journal, with a flash model that cuts power at chosen words of a write: pass. The C gate and a Python copy print the same events on simulated traces: pass (9 tests).
- **LaunchPad, simulated sensor.** `SIM FALL <ms> <g>` raised the free-fall and impact events on the board. A 227 ms fall printed a drop line and a 64 ms fall printed a hit. Event ids and counters continued across resets, including two resets forced by a power cut in the middle of a journal write (`SIM CUT`). Log: `logs/lp5187-sim-run3.txt`.
- **LaunchPad and BOOSTXL-EDUMKII, real sensor.** The board streamed the analog accelerometer (100 Hz, 12-bit ADC) over the serial port for 60 s per record, and the Mac replayed the gate on the stream. Two records: `traces/run1.bin` and `traces/run2.bin`.
- **Timing on the chip.** Four short tests: a 256-point FFT, the NPU on a stand-in model, SRAM retention through STANDBY1, and SPI after a wake.

**How far it got.**

| Step | Result | Recorded |
|---|---|---|
| Host tests of gate and journal | Pass, with power cuts inside writes | `tests/run.sh`, 2026-12-08 |
| Console on the board, simulated sensor | Drop and hit lines; ids and counters kept across resets and two forced power cuts | `logs/lp5187-sim-run3.txt`, 2026-11-06 |
| Record 1: stack hung from a cord, dropped about 33 in onto wood | 0 events; the gate never armed; one clipped impact near 53 s | `data/results/mspm0g5187.csv`, `dd_gate_events` |
| Record 2: stack held flat, dropped nine times onto thin cloth at the 12 in setting | 7 drops, 2 hits, 0 bad frames | `dd_gate_events` |
| 256-point FFT at 32 MHz | 2.17 ms | `fft256` row |
| NPU inference, stand-in model | 1.43 ms at 80 MHz, 3.18 ms at 32 MHz | `dd_npu_inference_ms` rows |
| NPU re-init after STANDBY1 | 20.6 us; needed after every wake | `dd_npu_reinit_us` rows |
| SRAM through STANDBY1 | 29.7 kB kept over 50 wakes, 0 wrong words | `dd_standby_sram_wrong_words` row |
| SPI after STANDBY1 | 320 of 320 lost untouched; 0 of 320 with the driver's save and restore | `dd_standby_spi_wrong_transfers` rows |
| Current in STANDBY1 | Not measured | `dd_standby_current_ua`, waiting |
| Trained drop classifier | Does not exist | `dd_classifier_holdout_accuracy`, not run |
| ADXL366 and ADXL371 sensors, Bluetooth | Not run | |

## Hardware used

| Part | What | Source |
|---|---|---|
| LP-MSPM0G5187 Rev. A | MSPM0G5187 LaunchPad development kit with the onboard XDS110 probe, MSPM0 SDK 2.11.00.07 | `bench/` timing tests, `traces/run1.capture.txt` |
| BOOSTXL-EDUMKII | Educational BoosterPack MKII, seated on the LaunchPad for both records; its Kionix KXTC9-2050 analog 3-axis accelerometer (plus or minus 2 g, 660 mV per g, 50 Hz) on J3 pins 23, 24 and 25 (PB14, PB15, PB16) | `README.md` of this folder |
| Mac | Intel Mac on USB, recording the serial stream and replaying the gate | `replay/capture_real.py` |
| Surfaces | Wood (record 1) and a thin cloth (record 2) | `traces/run1.capture.txt`, `traces/run2.capture.txt` |

The ADXL366 and ADXL371 accelerometers the gate is written for were not connected to anything.

## Every drop test that a file proves

Searched: the lab's design notebook (all folders, including its older work trees), this repository (`mspm0g5187/`, `docs/`, `data/`), the workshop and outputs folders, and the scratch and run folders. The search turned up two recorded drop sessions and three phone clips, nothing else.

| Test | Date | Count | Sensor | What the gate did | File |
|---|---|---|---|---|---|
| Record 1: hung from a cord, dropped about 33 in onto wood | 2026-11-07 | 1 drop, 60 s record | KXTC9 on the EDUMKII | No event (never armed); one impact clipped near 53 s | `traces/run1.bin` |
| Record 2: held flat, dropped onto thin cloth, 12 in setting | 2026-11-07 | 9 events in a 60 s record | KXTC9 on the EDUMKII | 7 drops, 2 hits | `traces/run2.bin` |
| Phone clips of the stack dropped onto a cloth (IMG_1714, IMG_1715, IMG_1717) | 2026-11-07 | 5 drops filmed (1, 1 and 3), counted by watching the clips | None recorded in the clips | Not applicable; the clips are not synchronized with a record, and heights are not stated | `site/media/drop-detector-bench.jpg` is a still; the clips are not kept here |
| A 5 s smoke test of the capture image | 2026-11-07 | 0 | The EDUMKII was on another board, so the inputs floated | Not a reading | not kept |

No other drop record, count or height was found. If more drops were recorded, their files were not in the folders searched.

**Limits, plainly.**

- **No impact measurement.** The BoosterPack's KXTC9 sensor is plus or minus 2 g, so every impact clips. A peak of 2 to 3 g in a record is a floor. The gate's impact mark here is any axis beyond 1.8 g, a stand-in for a 12 g threshold on a high-g part that was not connected.
- **The gate ran on the Mac.** The board recorded the stream. The board's own gate lines were not compared with the replay.
- **Heights are estimates.** Heights come from the free-fall time plus the 30 ms the gate arms late; nobody measured them. The nine drops in record 2 were not all from 12 in.
- **Record 1 found nothing.** The cause was not established. The stack swung on its cord and was tilted at rest (Y read -301 mg), so the flat-rest offsets were wrong, and the sensor's 50 Hz filter may also blur a short fall.
- **The NPU time is a stand-in.** TI's fall-detection model on synthetic input; its class output means nothing here. The README for that example gives 0.67 ms at 80 MHz. This run measured 1.43 ms, 2.1 times more, and the cause was not found.
- **Sleep current, Bluetooth and a custom board were not run.**

**The line.** Nothing is blocked. The open work is a real impact, a trained classifier and a gate running on the board.

| What went wrong | Tag | Cost | Fix |
|---|---|---|---|
| The first record had no armed event | **Unknown** | One record | Record 2 held the stack flat; cause of record 1 not established |
| The SPI lost every transfer after a STANDBY1 wake | **Vendor behavior** | One test | Save and restore the SPI registers on every wake; the SysConfig text says it keeps no registers in STOP or STANDBY |
| The NPU did not finish after a wake | **Vendor behavior** | One test | Re-init the NPU after every STANDBY1 wake (20.6 us) |
| Expected 0.3 ms to re-init and 0.67 ms to infer | **Our estimate** | None | Measured 20.6 us and 1.43 ms |

Verdict: partly. The free-fall rule sorted the nine falls of one real record into 7 drops and 2 short falls; no set-down was recorded, heights were not measured, and an earlier record gave no events. It needs a faster sensor and a record with the gate running on the board before it counts as a drop detector.

**What a bench session needs to do next.**

- Run the gate on the board, with the stack flat for the first second, and compare its `$FD` lines with the replay.
- Record drops with a sensor that reaches 16 g or more, at tape-measured heights, onto a fixed surface.
- Measure STANDBY1 current with a meter on the board's supply.
- Record labeled drops and set-downs before training anything.

- Related: [Alarm listener](2026-10-13-mspm0g5187-alarm-listener.md), the same board and NPU on sound.
