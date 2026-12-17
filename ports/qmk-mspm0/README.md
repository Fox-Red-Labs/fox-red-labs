# QMK firmware on the LP-MSPM0G5187

QMK 0.34.8 runs on the LP-MSPM0G5187 LaunchPad development kit: the board enumerates as a USB device, types a fixed string by itself and echoes 100 raw HID packets, in 3 of 3 runs. It builds in 25.7 kB of flash and 5.5 kB of static RAM. Status: partial. The flash EEPROM driver and the final source were not run.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md), this port's FAQ lines. **ChibiOS** is a small real-time operating system and **HAL** is its driver layer. **Raw HID** is a 32-byte two-way USB channel a host program can use, and **hidapi** is the host library that reads it. A **deferred executor** is QMK's timer that runs a function later; here it types the test string. **EEPROM** here is a block of memory QMK treats as saved settings, and **wear leveling** spreads its writes over flash sectors. **SysConfig** is TI's tool that writes a chip's pin and clock setup code, and **DriverLib** is TI's C library for the chip's parts. **NONMAIN** is the chip's boot and security settings region, which this port never writes.

QMK has no TI target and TI publishes no QMK example for this chip. This folder adds one: five small edits to QMK, a ChibiOS HAL port for the MSPM0 (`overlay/`), and a keyboard folder.

| Measured on the board | Value |
|---|---|
| Flash, static RAM | 25.7 kB, 5.5 kB (stack 3 kB included, 26.5 kB left for the heap) |
| USB configured by the host, from boot (firmware clock) | 0.51 to 0.76 s |
| Typed string `FOXRED-G5187-QMK-TEST` + Enter, read as HID reports | 3 of 3 per run, 3 of 3 runs, 0 malformed reports |
| Raw HID echo, 32-byte packets | 100 of 100 per run, 3 of 3 runs, 2.0 ms round trip |
| Matrix scan rate | 16,235 to 16,252 per s |
| Key-report latency (raw HID command to first key-down report, host clock) | median 2.0 ms, max 3.1 ms |
| QMK's STM32F072 onekey build, same tag and compiler (build size only) | 22.8 kB flash; this keyboard is 2.9 kB larger and adds raw HID, the deferred executor and the scan counter |

Every number is in `logs/size.txt` or `logs/transient-proof-run1.txt` to `run3.txt`; the rows are in `RESULTS-ROWS.csv`. The host also saw the Mac list the device 0.19 to 0.43 s after the flash or reset command returned. That clock starts later than the firmware's, so the two are not one measurement.

## How it works

QMK's `platforms/chibios` layer takes a new MCU through `mcu_selection.mk` plus start-up, linker script and HAL files that live in QMK's ChibiOS-Contrib fork. Those files are in `overlay/` and the build scripts copy them into `lib/chibios-contrib`. They hold the USB driver, the pin driver and the tick; the clock tree comes from SysConfig-generated code (`board/`).

The keyboard interface announces vendor usage page 0xFF00 (`KEYBOARD_VENDOR_USAGE_PAGE`, one of the QMK edits), so the host does not treat it as a typing keyboard. `host/qmk_check.py` reads its reports through hidapi; the run logs list it as `keyboard interface (0xFF00)`.

`qmk-edits.patch` adds 45 lines in 5 QMK files: the MCU block in `mcu_selection.mk`, the processor name in two lists, a CPU clock and USB endpoint field in `chibios_config.h`, and the vendor usage page.

The keyboard (`keyboard/`, installed as `keyboards/frl/lp_mspm0g5187`) has two direct matrix pins, PA7 (user switch S2) and PA14 (unused, pulled up), and raw HID commands for echo, counters and typing now. The deferred executor types the test string every 3 s after enumeration.

## Run it

Hands needed: none, once the board is connected. Run every command from `ports/qmk-mspm0`. `xdsdfu -e`, in CCStudio's `ccs_base/common/uscif/xds110` folder, prints the probe serial.

1. Fetch QMK at the commit this port was built from, with its submodules and a venv holding the `qmk` tool and `hidapi`: `bash fetch-qmk.sh <new empty folder>`. It clones `https://github.com/qmk/qmk_firmware` at tag 0.34.8 (commit `ec8a1b6549a0`) and stops if the commit differs.
2. Install an Arm GNU toolchain and GNU make, the MSPM0 SDK 2.11.00.07, UniFlash 9.6.0 (its `dslite.sh` command-line loader) and libhidapi. The versions read from the machine used are in `logs/tool-versions.txt`.
3. Build, flash and check:

```
export SCRATCH=<the folder from step 1> GCC_BIN=<arm-none-eabi-gcc folder> MAKE_BIN=<GNU make folder> MSPM0_SDK=<SDK folder>
export DSLITE=<dslite.sh> OBJCOPY=<arm-none-eabi-objcopy> XDS110RESET=<xds110reset>
export HIDAPI_LIB=<path to libhidapi>           # needed when qmk_check.py stops with "libhidapi not found"
bash build.sh                                   # prints size lines; writes out/qmk_transient.*
bash host/run3.sh out/qmk_transient.elf <probe serial> run   # flash, then 3 runs of host/qmk_check.py
```

`flash.sh` pads the image to a multiple of 16 bytes, writes it at 0x0 and prints `Program verification successful`. It reads the board's `.ccxml` from `../../mspm0g5187`. Each run ends with `RESULT: PASS (8 of 8 checks)`.

Restore the board to its saved firmware with `python3 ../../tools/frl/frl.py restore <backup folder> --probe <probe serial>`. The backup of this run is in `logs/backup.txt`; the restore matched it (`logs/restore.txt`).

## EEPROM

The proven image uses QMK's transient (RAM) EEPROM driver. A second driver, `keyboard/wear_leveling_mspm0.c`, keeps the EEPROM in two 1 kB sectors of data flash (0x41D01800, main region, never NONMAIN) behind QMK's wear-leveling layer. Its image builds at 27.4 kB (`FRL_EEPROM=wl bash build.sh`). Its proof runs failed. The first flash stopped with `Error in image size. Length of block is 27204, but it should be divisible by 8 since Flash Programmer writes in 64-bits` (`logs/wl-proof-run1.txt`), and runs 2 and 3 saw no device in 25 s. The probe then gave connect errors (`logs/restore-after-wl-attempt.txt`), so the padded flash of this image was not tried. Flash persistence is untested.

## Limits

- One board, one compiler (GNU Arm Embedded 14.3.1, `-Os`, no LTO), an 80 MHz clock whose tick reads 0.5 percent fast.
- Two keys only, no matrix scan beyond direct pins, no RGB, display or audio.
- USB suspend, resume and unplug are not tested.

## What this does not show

- The EEPROM commands and boot counter in the final source (25.9 kB) were not run; the proof runs used the source before they were added.
- The wear-leveling driver and any flash persistence did not run.

| Against the written expectation (`EXPECTATION.txt`) | Expected | Measured |
|---|---|---|
| Flash | 32 to 45 kB | 25.7 kB |
| Static RAM | 12 to 20 kB | 5.5 kB |
| Enumeration | 0.5 to 1.2 s | 0.51 to 0.76 s |
| Scan rate | 15 to 60 kHz | 16.2 kHz |
| Size against the F072 build | +5 to +15 kB | +2.9 kB |

Flash, RAM and the size difference came in below range; the cause is not established.

## Source and licence

QMK is under the GNU General Public License version 2: `QMK-LICENSE` is a copy of upstream's `LICENSE`, and its source files carry the "version 2 or any later version" header. Upstream: https://github.com/qmk/qmk_firmware, tag 0.34.8. Its submodules `lib/chibios` (licence file: GPL version 3) and `lib/chibios-contrib` (HAL files with Apache 2.0 headers) are QMK's forks. `fetch-qmk.sh` fetches them; they are not copied into this repository, and there is no `third-party/qmk` folder.

| In this folder | Relation to upstream | Licence in the file's own header |
|---|---|---|
| `qmk-edits.patch` | edits to QMK files | the licence of the QMK files it changes |
| `keyboard/` (`.c`, `.h`) except the two TI files | written for QMK's keyboard API | SPDX GPL-2.0-or-later |
| `keyboard/boards/LP_MSPM0G5187/ti_msp_dl_config.*`, `board/gen/` | SysConfig output | TI's header text (not changed) |
| `overlay/` | HAL port in ChibiOS-Contrib's layout, written for this port | Apache 2.0 |
| MSPM0 SDK headers and DriverLib | not copied; read from the SDK | TI's licence |

A firmware image built from these files contains code under the GNU General Public License, so a product that ships it distributes that code under that licence, and its maker reads the licence terms.

Next: run the wear-leveling EEPROM driver once the board is back. `BOARD-DOC-LINES.md` lists the problems met while building and flashing, with their fixes.
