# Klipper on the LP-MSPM0G3507

Klipper runs on the LP-MSPM0G3507 with a new `src/mspm0` written for it. Klipper is a 3D-printer firmware: its host program (`klippy`) runs on a computer and drives a microcontroller over serial. It had no TI Arm target; this port adds the MSPM0G3507 (startup, scheduler timer, UART, GPIO).

**Status: Runs.** `console.py` (Klipper's serial console) identifies the board and lists its 88 commands, and `klippy.py` reaches "ready" with output pins. 23 of 23 checks pass in each of 3 runs (69 of 69), each with 300 s of statistics and no "Timer too close", no "Lost communication" and no shutdown. Klipper's step rate benchmark passes down to 55 ticks of the 32 MHz clock for one stepper and 233 for three.

| Measure | Result | Where |
|---|---|---|
| Image | 22.0 kB of 128 kB flash, 1.1 kB static RAM of 32 kB | `logs/size.txt` |
| Checks | 23 of 23 in each of 3 runs | `logs/run1.txt`, `run2.txt`, `run3.txt`, `logs/runs-stdout.txt` |
| Step rate, one stepper | 55 ticks, 582K steps/s | `logs/bench.txt` |
| Step rate, three steppers | 233 ticks, 412K steps/s | `logs/bench.txt` |
| Clock | 1.08 percent fast against the host (last estimates 32,344,980 to 32,347,415 Hz) | `logs/summary-run*.json` |

Limits: no ADC, hardware PWM, SPI, I2C, USB, CAN or 80 MHz clock, and no printer was attached, only a bare MCU with output pins. Step output was not watched on a logic analyser.

Terms: [vocab](../../docs/vocab.md). **SET_PIN** is a `klippy` command that sets an output pin. **Soft PWM** is a pin that Klipper's scheduler switches on and off in software. "Timer too close" is the MCU reporting that it was told to act at a time already past. Checked on 2026-12-14 on one LP-MSPM0G3507 with Klipper master commit `9ef7a5b018ce`; tool versions are in `logs/tool-versions.txt`. 1 kB = 1,024 bytes.

## The board

MSPM0G3507: Arm Cortex-M0+, 128 kB flash, 32 kB RAM (`mspm0g3507/README.md`). The chip boots on SYSOSC at 32 MHz, which clocks CPU, UART and timer, so Klipper's `CLOCK_FREQ` is 32,000,000. Serial is UART0 on PA10 (TX) and PA11 (RX), the probe's serial port, at 250000 baud. The scheduler timer is TIMG12 (32 bit) compare channel 0. Pads used: PB22 (red LED), PB26 (green LED, soft PWM), PA12 (read back), and PA12 to PA14 steps with PA15 direction for the benchmark.

## Before you run it

The run rewrites the whole main flash and the board no longer runs its old firmware afterwards. Back it up first and keep the backup:

```bash
python3 tools/frl/frl.py backup --board mspm0g3507 --probe <probe serial>
```

To get back, run this with the backup folder `frl backup` printed; you should see `OK: restored and read back <backup folder name>` (`logs/restore.txt`):

```bash
python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>
```

## Path

Each run flashes the image, resets, then checks `console.py` identify, `klippy.py` ready, `SET_PIN` read back on PA12, 300 s of soft PWM on the green LED, and the log for forbidden text.

You need the board, arm-none-eabi-gcc 14 with newlib, `rsync`, `patch`, a Python 3.12 venv holding Klipper's `scripts/klippy-requirements.txt`, and xPack OpenOCD.

```bash
export KLIPPER=<folder>/klipper KVENV=<folder>/venv
git clone https://github.com/Klipper3d/klipper.git $KLIPPER && git -C $KLIPPER checkout 9ef7a5b018ce7e5c35ea1a5f25ffe332d9bf9247
ports/klipper-mspm0/build.sh
python3 ports/klipper-mspm0/host/klipper_host.py run --probe <probe serial> --runs 3 --seconds 300   # about 19 minutes from the start times in logs/run1.txt to run3.txt
python3 ports/klipper-mspm0/host/klipper_host.py bench --probe <probe serial>
```

You should see `TOTAL 69 of 69 (PASS)` (`logs/runs-stdout.txt`). The script flashes with `frl flash`, resets with OpenOCD's `mspm0_board_reset` and talks to the probe's serial port. `build.sh` lays the port over the clone and builds with `make CPP=arm-none-eabi-cpp`.

## Measurements

| Measure | Result | Method and limits |
|---|---|---|
| Serial baud | 250000, held in 3 of 3 runs | 0 invalid bytes in the 900 s of windows. 16 to 38 bytes were retransmitted per run (`summary-run*.json`); not explained |
| MCU load | awake 0.11 percent mean, 1.1 percent worst second; task average 12 us | Klipper's `mcu_awake` and `mcu_task_avg` over 300 s with one 50 Hz soft-PWM pin |
| Clock sync | stdev 90 to 800 Hz over the second half of each run | Klipper's `freq` statistic; 1.0108 board seconds per host second |
| Start-up | 16.5 to 18.3 s from the reset command to `console.py` connected | `summary-run*.json` |
| Step rate | 55 ticks (582K steps/s), 233 ticks for three (412K) | `docs/Benchmarks.md` test: `queue_step` of 60,000 steps, `invert_step=-1 step_pulse_ticks=0`, lowest passing ticks by bisection, confirmed 3 times |

Klipper's STM32F042 table lists 59 and 249 ticks of a 48 MHz clock (page "Benchmarks", section "STM32F042 step rate benchmark", <https://github.com/Klipper3d/klipper/blob/9ef7a5b018ce7e5c35ea1a5f25ffe332d9bf9247/docs/Benchmarks.md>), and 814K and 578K steps/s (page "Features", step rate table, <https://github.com/Klipper3d/klipper/blob/9ef7a5b018ce7e5c35ea1a5f25ffe332d9bf9247/docs/Features.md>); both read on 2026-12-14 at the commit this port builds. This port reaches 71 and 71 percent of those step rates at a lower clock. Ticks do not compare across clocks; steps a second do.

`EXPECTATION.txt`, written after the first build and before the first run, forecast about 90 and 370 ticks. The board needed fewer ticks than forecast, 55 and 233. The cause is not found. A pass means the MCU never reported a timer or step error at that rate.

## What broke

- **Klipper's host helper does not build on macOS.** `klippy/chelper` includes `sys/prctl.h` and `linux/can.h`. Two guards (`board/klippy-macos.patch`) make it build.
- **Reading a pad through OpenOCD can reset the MCU.** The target script `ti_mspm0.cfg` writes a reset to the debug power block on every attach. `host/ocd_noreset.sh` removes that handler before `init`, and the runs read the pad through it. The run that showed the restart is not kept, so this page gives no number for it.
- **The timer needs a hand-raised event.** TIMG12 compare fires only on equality, so `timer_set` raises the event by hand when the counter has already reached the target.

## Changes to Klipper

Klipper gains a folder `src/mspm0`, `lib/mspm0/include` (TI headers), two lines in `src/Kconfig`, and the two macOS guards in `klippy/chelper`. Files are in `board/`.

## Source and license

Klipper is licensed GPL-3.0 (`third-party/klipper/LICENSE` is the project's `COPYING`, GNU General Public License version 3, 29 June 2007). The Klipper source is not kept in this repository: `build.sh` expects a clone of `github.com/Klipper3d/klipper` at commit `9ef7a5b018ce7e5c35ea1a5f25ffe332d9bf9247` (see `third-party/klipper/README.md`). In this folder, `board/src-mspm0/gpio.c`, `gpio.h`, `internal.h`, `main.c`, `serial.c` and `timer.c` carry the line "This file may be distributed under the terms of the GNU GPLv3 license." and are written to be added to Klipper. `board/klipper-kconfig.patch` and `board/klippy-macos.patch` are diffs of Klipper files. `board/vendor/` holds TI's register headers, unchanged, with BSD 3-clause text in each file. A product that ships this firmware must offer it under GPL-3.0 with its complete source, including this port's files.

## Not measured yet

The benchmark steps have not been watched. To watch them, put a logic analyser or scope on J4 pin 32 (PA12) and J4 pin 31 (PA13), plus PA14 (header pin in `mspm0g3507/README.md`), ground at any GND pin, then rerun `python3 host/klipper_host.py bench`. Until then the step rate rests on the MCU reporting no error.

## Restore

The board's flash was backed up before the first write and restored after the last run with `frl restore` (`logs/restore.txt`). The read-back matched the backup (main flash sha256 6f4cf7d628ae8cb3, non-main ae11f37c83eceefe). OpenOCD's own verify step reported a CRC-routine error, so the read-back is the check. The board no longer runs Klipper.

## FAQ

Board questions are in [`mspm0g3507/FAQ.md`](../../mspm0g3507/FAQ.md). Entries from this port, each with what caused it:

### Klipper's host helper stops on `sys/prctl.h` or `linux/can.h` on macOS. Why?

Apply `board/klippy-macos.patch`, which guards both includes with `__linux__`. `klippy/chelper` includes Linux-only headers.

### klippy restarts the MCU when a pad is read through OpenOCD. Why?

Attach through `host/ocd_noreset.sh`. The stock `ti_mspm0.cfg` writes a reset to the debug power block on every attach (stated in the header of that script); the run that showed the restart is not kept.

### A timer driver on this chip misses a target that has already passed. Why?

`timer_set` in `board/src-mspm0/timer.c` raises the event by hand when the counter has reached the target. TIMG12 compare fires only on equality (from the code and its comments; no log of the failure without the fix).

### OpenOCD reports a failed verify after writing flash. Is the image bad?

Check the read-back, not OpenOCD's verify. OpenOCD's verify step reported a CRC-routine error while the read-back hashes matched the backup (`logs/restore.txt`).

### Why were 16 to 38 bytes per run retransmitted?

 Counts are in `logs/summary-run*.json`; no cause was found.
