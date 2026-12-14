# C2000 (LAUNCHXL-F2800137, LAUNCHXL-F28P65X): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `f2800137`, `f28p65x`.

Counts: 8 ports, 6 cross-chip tests, 16 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| An STM32 open-source FOC library's math and PWM calls on the LAUNCHXL-F2800137 | Works | f2800137 | The portable math of an open-source STM32 FOC project (Clarke, Park, space-vector PWM, PI, filter, PLL, observer) builds for the LAUNCHXL-F2800137 with one changed line and one preinclude, and 14 of 16 output lines equal the host's, two sums within 0.06 percent. | [`docs/experiments/2026-11-13-f2800137-driver-tests-and-foc-math.md`](../../../docs/experiments/2026-11-13-f2800137-driver-tests-and-foc-math.md) | [f2800137](../../../data/results/f2800137.csv) 1 |
| BitNetMCU on a C2000 control chip (LAUNCHXL-F2800137) | Works | f2800137 | BitNetMCU's 64-wide CNN reads all 10 test digits right on the LAUNCHXL-F2800137. | [`ports/bitnetmcu/README.md`](../../../ports/bitnetmcu/README.md) | [f2800137](../../../data/results/f2800137.csv) 2 |
| C2000 current-loop code on the LP-AM13E230 | Works | f2800137 | The same current-loop step, trigger to new PWM, runs about twice as fast on the LP-AM13E230 as on the LAUNCHXL-F2800137. | [`docs/experiments/2026-10-11-current-loop-three-mcus.md`](../../../docs/experiments/2026-10-11-current-loop-three-mcus.md) | _f2800137 none_ |
| ESP32-BLE-Gamepad (a Bluetooth HID gamepad library) on TI, ST and C2000 boards | Works | f2800137 | The ESP32-BLE-Gamepad descriptor and reports match the library's output byte for byte on four boards, and 15 of 15 button changes from the LP-EM-CC2340R5 reached a Mac as gamepad reports. | [`docs/experiments/2026-10-19-esp32-ble-gamepad-port-matrix.md`](../../../docs/experiments/2026-10-19-esp32-ble-gamepad-port-matrix.md) | [f2800137](../../../data/results/f2800137.csv) 4 |
| RT-Thread 5.3.0 on the LAUNCHXL-F2800137 | Works | f2800137 | RT-Thread 5.3.0, kernel and msh shell, runs on the LAUNCHXL-F2800137 at 120 MHz: 56.1 kB of flash and 15.8 kB of RAM, 25 of 25 host checks in each of 5 runs, `1,117 CPU cycles` (9.3 us) per thread switch between two equal-priority threads. | [`ports/rt-thread-c2000/README.md`](../../../ports/rt-thread-c2000/README.md) | [f2800137](../../../data/results/f2800137.csv) 11 |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | f2800137 | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | [`ports/ulisp/README.md`](../../../ports/ulisp/README.md) | [f2800137](../../../data/results/f2800137.csv) 2 |
| CC1407P host driver on the LAUNCHXL-F2800137 | Could work | f2800137 | The CC1407P driver files compile for the LAUNCHXL-F2800137 with a compatibility header, and a field-by-field packer gives the same 315 octets as an Arm host. | [`docs/experiments/2026-10-25-f2800137-cc1407p-wire-packer.md`](../../../docs/experiments/2026-10-25-f2800137-cc1407p-wire-packer.md) | [f2800137](../../../data/results/f2800137.csv) 5 |
| u8g2 display library on the LAUNCHXL-F2800137 | Should work | f2800137 | u8g2 2.37.1 compiles and links for the C28x with no change to its files once uint8_t is defined as unsigned char: 19 kB of flash and 8.3 kB of RAM for text and one font. With C2000Ware's 16-bit uint8_t both fonts fail with error #145. Not run on a display. | [`docs/experiments/2026-10-08-f2800137-u8g2.md`](../../../docs/experiments/2026-10-08-f2800137-u8g2.md) | _f2800137 none_ |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X47 | in | Plain C | Zephyr host (TI's fork) | F2800137 | TI's CC1407P host driver (7 files) compiled for the C28x of the LAUNCHXL-F2800137 | Works | Works | 7 tried: 0 unchanged, 7 after edits; behavior verified | yes | [`docs/experiments/2026-10-25-f2800137-cc1407p-wire-packer.md`](../../../docs/experiments/2026-10-25-f2800137-cc1407p-wire-packer.md) |
| X48 | in | Plain C | MSPM0G3507 | F2800137 | BitNetMCU's 64-wide CNN inference code (the C that ran on the LP-MSPM0G3507) built for the C28x and run on the LAUNCHXL-F2800137 | Could work | Could work | 1 tried: 1 after edits; behavior verified | yes | [`ports/bitnetmcu/README.md`](../../../ports/bitnetmcu/README.md) |
| X49 | out | Plain C | F2800137 | AM13E230 | One field-oriented current-loop step (foc.c, F28-style C, single precision, sine and cosine on each chip's TMU), the same file in every build, with a PWM-triggered ADC conversion starting each pass | Works | Works | 1 tried: 1 unchanged; behavior verified | yes | [`docs/experiments/2026-10-11-current-loop-three-mcus.md`](../../../docs/experiments/2026-10-11-current-loop-three-mcus.md) |
| X50 | out | Plain C | F2800137 | AM263P | One field-oriented current-loop step (foc.c, F28-style C, single precision, sine and cosine on each chip's TMU), the same file in every build, with a PWM-triggered ADC conversion starting each pass | Works | Works | 1 tried: 1 unchanged; behavior verified | yes | [`docs/experiments/2026-10-11-current-loop-three-mcus.md`](../../../docs/experiments/2026-10-11-current-loop-three-mcus.md) |
| X53 | in | Plain C app, per-layer glue | MSPM0L1306 (three-ways app) | 11 boards: G5187, G3519, C1104, MSPM33C321A, AM13E230, CC35X1, CC2755P10, CC2340R5, F2800137, AM62L (plus the L1306 rerun) | One application file (portability/three-ways/common/app.c: ADC average, a console line, LED toggle, once a second), unchanged, on each board through its cheapest layer | Works | Works | 11 tried: 11 unchanged, 11 with glue; behavior verified | yes | [`portability/three-ways/README.md`](../../../portability/three-ways/README.md) |
| X66 | in | DriverLib | MSP430FR2433 | F2800137 | TI's MSP430FR2433 persistent-counter example (a FRAM variable that survives reset) rewritten for the LAUNCHXL-F2800137, a C2000 chip: the FRAM variable became a flash log in sector 100 (64-bit slots), written through the Flash API from RAM, the register writes driverlib calls | Could work | Could work | 1 tried: 1 after edits; behavior verified | yes | [`ports/msp430-to-mspm0/README.md`](../../../ports/msp430-to-mspm0/README.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Works | C2000 CGT 25.11 | [`site/board-f2800137.html`](../../../site/board-f2800137.html) |
| Compilers | GCC | Not for this chip | C28x has no GCC | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Compilers | IAR Embedded Workbench | Not for this chip | No IAR compiler for C28x | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Compilers | Keil MDK | Not for this chip | No Arm compiler for C28x | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Ways to build and flash | Terminal, no IDE | Works | Blink by script, 4.6 s | [`site/board-f2800137.html`](../../../site/board-f2800137.html) |
| Ways to build and flash | The frl tool | Works | F2800137: 61 s, pattern checked on the pin, restore matched (2026-11-08) | [`docs/frl.md`](../../../docs/frl.md) |
| Operating systems | FreeRTOS | Not for this chip | Not in public C2000Ware | [`site/project-run-freertos.html`](../../../site/project-run-freertos.html) |
| Operating systems | Zephyr | Not for this chip | C28x is not in upstream Zephyr (issue 96186); TI said no plans | [`data/results/f2800137.csv`](../../../data/results/f2800137.csv) |
| Operating systems | Linux | Not for this chip | Microcontroller; no Linux port |  |
| Maker platforms | ESPHome | Not for this chip | No ESPHome platform; the platforms cover only CC23xx, CC27xx and CC35xx | [`ports/esphome-ti/README.md`](../../../ports/esphome-ti/README.md) |
| Maker platforms | Arduino | Not for this chip | No core found 17 Oct 2026; only Energia-era TI cores exist (MSP430, MSP432, Tiva) | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | PlatformIO | Not for this chip | None in the registry 17 Oct 2026; its only TI platform is MSP430 | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | MicroPython | Not for this chip | No Zephyr, so no port | [`data/results/f2800137.csv`](../../../data/results/f2800137.csv) |
| Maker platforms | Rust (embassy) | Not for this chip | No crate found 17 Oct 2026; embassy-mspm0 covers MSPM0 only | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Smart home | Matter | Not for this chip | No radio on the chip |  |
| Smart home | Thread | Not for this chip | No radio on the chip |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [f2800137](../../../data/results/f2800137.csv) | 471 | measured 379, not_run 27, not_applicable 24, does_not_fit 19, waiting 12, not_supported 5, failed 3, computed 2 |
| [f28p65x](../../../data/results/f28p65x.csv) | 32 | measured 29, waiting 2, does_not_fit 1 |
