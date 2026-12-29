# mmWave radar (IWRL6432BOOST, IWRL6432): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `iwrl6432boost`.

Counts: 4 ports, 7 cross-chip tests, 15 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| MCU+ SDK examples on the IWRL6432BOOST radar | Works | iwrl6432boost | MCU+ SDK examples build in a radar SDK project, and uart_echo and gpio_led_blink ran on the IWRL6432BOOST. | [`portability/everywhere/mcuplus-compat/README.md`](../../../portability/everywhere/mcuplus-compat/README.md) | _iwrl6432boost none_ |
| IWRL6432 chirp configuration calculator: range, velocity and timing from a .cfg file | Could work | iwrl6432boost | A Python tool that reads the chirp and frame commands of an IWRL6432 .cfg and prints range resolution, maximum range, velocity limits, frame timing and angle resolution with their sources, or designs a chirp for targets. 28 unit tests pass in 3 of 3 runs on the host and all 14 lab cfg files parse (each prints at least one warning). No sensor was connected: nothing was run against a board. | [`ports/radar-chirp-tool/README.md`](../../../ports/radar-chirp-tool/README.md) | [iwrl6432boost](../../../data/results/iwrl6432boost.csv) 3 |
| Open radar readers on the IWRL6432BOOST: the ROS driver, the Python SDK 3 reader, the gesture recognizer | Could work | iwrl6432boost | Once the board sends the standard point format (guiMonitor 1), the most-forked Python mmWave SDK 3 reader reads every point of two recorded walks with its parser unedited; the reference ROS 1 driver publishes every point when frames come every 50 ms, nothing at the board's 250 ms; the most-starred gesture recognizer reads no frame, because it expects an AWR1642 SDK 2 layout and near-field gestures at 10 frames a second. | [`docs/experiments/2026-11-03-iwrl6432boost-sdk3-python-reader.md`](../../../docs/experiments/2026-11-03-iwrl6432boost-sdk3-python-reader.md) | [iwrl6432boost](../../../data/results/iwrl6432boost.csv) 8 |
| TI mmWave people tracker in Home Assistant, as an ESPHome component (host replay only) | Could work | iwrl6432boost | Host replay only. An ESPHome external component reads the IWRL6432BOOST people-tracker target list (TLV 308) from a UART and publishes target count, per-target x, y and distance, and rectangular zone occupancy: 45 of 45 host checks passed in 3 identical runs, the parser read 241 of 241 frames of one real capture (no TLV 308 in it), and the compiled ESPHome host program published the right count for 328 of 328 replayed frames through a pseudo-terminal. No radar was connected and no Home Assistant instance was touched. | [`ports/esphome-radar-ti/README.md`](../../../ports/esphome-radar-ti/README.md) | [iwrl6432boost](../../../data/results/iwrl6432boost.csv) 14 |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X35 | in | MCU+ drivers | AM263P | IWRL6432 | Every AM263Px MCU+ SDK driver example whose twin by name exists in the MMWAVE-L-SDK 05.05.04.02: the AM263P app files dropped into the radar SDK's project (radar SysConfig, main.c, linker kept), built on this Mac, flashed with arprog, run | Should work | Should work | 23 tried: 11 unchanged, 19 with glue; behavior verified | yes | _matrix row only_ |
| X36 | out | MCU+ drivers | IWRL6432 | AM263P | The reverse: the radar SDK's driver example app files in the AM263Px SDK's projects (r5fss0-0 nortos), built | Should work | Should work | 19 tried: 11 unchanged, 15 with glue; built | no | _matrix row only_ |
| X59 | within | Firmware and cfg, SDK upgrade | IWRL6432 (IWRL6432BOOST, TI Presence_Demo 05.04.00.01) | IWRL6432 (our own MMWAVE-L-SDK 05.05.04.02 build) | TI's motion_and_presence_detection demo (MMWAVE-L-SDK 05.05.04.02) built for the target's SDK variant on a Mac with its boot image, plus our people-count-250ms.cfg ported by portability/radar-family/port_cfg.py and checked offline against the firmware's CLI table by cli_check.py; variant xwrL64xx-evm | Should work | Should work | 1 tried: 1 unchanged, 1 after edits; built | no | [`portability/radar-family/README.md`](../../../portability/radar-family/README.md) |
| X60 | within | Firmware and cfg, same build | IWRL6432 (IWRL6432BOOST) | AWRL6432 (automotive, same EVM per SWRU596) | TI's motion_and_presence_detection demo (MMWAVE-L-SDK 05.05.04.02) built for the target's SDK variant on a Mac with its boot image, plus our people-count-250ms.cfg ported by portability/radar-family/port_cfg.py and checked offline against the firmware's CLI table by cli_check.py; same xwrL64xx-evm image as X59 | Should work | Should work | 1 tried: 1 unchanged, 1 after edits; built | no | [`portability/radar-family/README.md`](../../../portability/radar-family/README.md) |
| X61 | within | Firmware and cfg, package variant | IWRL6432 (IWRL6432BOOST) | IWRL6432AOP (antenna on package) | TI's motion_and_presence_detection demo (MMWAVE-L-SDK 05.05.04.02) built for the target's SDK variant on a Mac with its boot image, plus our people-count-250ms.cfg ported by portability/radar-family/port_cfg.py and checked offline against the firmware's CLI table by cli_check.py; variant xwrL64xx-aop (SysConfig --package AOP, RF patch xWRL6432_AOP) | Should work | Should work | 1 tried: 1 unchanged, 5 after edits; built | no | [`portability/radar-family/README.md`](../../../portability/radar-family/README.md) |
| X62 | within | Firmware and cfg, 77 GHz part | IWRL6432 (IWRL6432BOOST) | IWRL1432 (76-81 GHz) | TI's motion_and_presence_detection demo (MMWAVE-L-SDK 05.05.04.02) built for the target's SDK variant on a Mac with its boot image, plus our people-count-250ms.cfg ported by portability/radar-family/port_cfg.py and checked offline against the firmware's CLI table by cli_check.py; variant xwrL14xx-evm (-DSOC_XWRL14XX, xwrL14xx libraries, RF patch xWRL1432) | Should work | Should work | 1 tried: 1 unchanged, 2 after edits; built | no | [`portability/radar-family/README.md`](../../../portability/radar-family/README.md) |
| X63 | within | Firmware and cfg, same build | IWRL6432 (IWRL6432BOOST) | AWRL1432 (automotive, 76-81 GHz) | TI's motion_and_presence_detection demo (MMWAVE-L-SDK 05.05.04.02) built for the target's SDK variant on a Mac with its boot image, plus our people-count-250ms.cfg ported by portability/radar-family/port_cfg.py and checked offline against the firmware's CLI table by cli_check.py; same xwrL14xx-evm image as X62 | Should work | Should work | 1 tried: 1 unchanged, 2 after edits; built | no | [`portability/radar-family/README.md`](../../../portability/radar-family/README.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Works | 2 of 23 driver examples ran (UART echo, GPIO) | [`site/portability-proven.html`](../../../site/portability-proven.html) |
| Compilers | GCC | Not for this chip | No GCC projects in the SDK | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Compilers | IAR Embedded Workbench | Not for this chip | Not in the SDK | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Compilers | Keil MDK | Not for this chip | Not in the SDK | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Ways to build and flash | Terminal, no IDE | Works | Built and flashed from the Mac | [`site/portability-proven.html`](../../../site/portability-proven.html) |
| Operating systems | Zephyr | Not for this chip | No board or SoC in Zephyr 4.4.2 | [`data/results/iwrl6432boost.csv`](../../../data/results/iwrl6432boost.csv) |
| Operating systems | Linux | Not for this chip | Microcontroller; no Linux port |  |
| Maker platforms | ESPHome | Not for this chip | No ESPHome platform; the platforms cover only CC23xx, CC27xx and CC35xx | [`ports/esphome-ti/README.md`](../../../ports/esphome-ti/README.md) |
| Maker platforms | Arduino | Not for this chip | No core found | [`iwrl6432boost/README.md`](../../../iwrl6432boost/README.md) |
| Maker platforms | PlatformIO | Not for this chip | None found | [`iwrl6432boost/README.md`](../../../iwrl6432boost/README.md) |
| Maker platforms | MicroPython | Not for this chip | No Zephyr board, so no port | [`data/results/iwrl6432boost.csv`](../../../data/results/iwrl6432boost.csv) |
| Maker platforms | Rust (embassy) | Not for this chip | No crate found 17 Oct 2026; embassy-mspm0 covers MSPM0 only | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Smart home | Home Assistant | Could work | Bridge passed its self test and a replay; Home Assistant answered a ping; live run not finished | [`iwrl6432boost/README.md`](../../../iwrl6432boost/README.md) |
| Smart home | Matter | Not for this chip | No radio on the chip |  |
| Smart home | Thread | Not for this chip | No radio on the chip |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [iwrl6432boost](../../../data/results/iwrl6432boost.csv) | 137 | measured 79, waiting 34, not_supported 12, not_run 10, failed 2 |
