# AM26x (LP-AM263P): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `am263p`.

Counts: 0 ports, 4 cross-chip tests, 15 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| _none on record_ | | | | | |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X32 | in | Plain C | MSPM0G3519 | AM263P | TI's cmsis_dsp_fft_q15 example (MSPM0 SDK) in the MCU+ SDK empty project for the R5F, app unchanged, one-line shim for the init call | Works | Works | 1 tried: 1 with glue; behavior verified | yes | [`portability/everywhere/am263p-fft/README.md`](../../../portability/everywhere/am263p-fft/README.md) |
| X35 | out | MCU+ drivers | AM263P | IWRL6432 | Every AM263Px MCU+ SDK driver example whose twin by name exists in the MMWAVE-L-SDK 05.05.04.02: the AM263P app files dropped into the radar SDK's project (radar SysConfig, main.c, linker kept), built on this Mac, flashed with arprog, run | Should work | Should work | 23 tried: 11 unchanged, 19 with glue; behavior verified | yes | _matrix row only_ |
| X36 | in | MCU+ drivers | IWRL6432 | AM263P | The reverse: the radar SDK's driver example app files in the AM263Px SDK's projects (r5fss0-0 nortos), built | Should work | Should work | 19 tried: 11 unchanged, 15 with glue; built | no | _matrix row only_ |
| X50 | in | Plain C | F2800137 | AM263P | One field-oriented current-loop step (foc.c, F28-style C, single precision, sine and cosine on each chip's TMU), the same file in every build, with a PWM-triggered ADC conversion starting each pass | Works | Works | 1 tried: 1 unchanged; behavior verified | yes | [`docs/experiments/2026-10-11-current-loop-three-mcus.md`](../../../docs/experiments/2026-10-11-current-loop-three-mcus.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Works | CoreMark, FOC step | [`site/benchmarks.html`](../../../site/benchmarks.html) |
| Compilers | GCC | Not for this chip | No GCC projects in the SDK | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Compilers | IAR Embedded Workbench | Not for this chip | No IAR example projects | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Compilers | Keil MDK | Not for this chip | Not in the SDK | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Ways to build and flash | Terminal, no IDE | Works | Build 5.9 s, RAM load | [`site/benchmarks.html`](../../../site/benchmarks.html) |
| Operating systems | FreeRTOS | Works | TI's FreeRTOS example: semaphore task switch 6.06 µs at 400 MHz | [`data/results/am263p.csv`](../../../data/results/am263p.csv) |
| Operating systems | Zephyr | Works | An out-of-tree board: hello_world boots and prints on R5FSS0-0 beside TI's FreeRTOS; upstream has none | [`am263p/RESULTS-am263p.md`](../../../am263p/RESULTS-am263p.md) |
| Operating systems | Linux | Not for this chip | Microcontroller; no Linux port |  |
| Maker platforms | ESPHome | Not for this chip | No ESPHome platform; the platforms cover only CC23xx, CC27xx and CC35xx | [`ports/esphome-ti/README.md`](../../../ports/esphome-ti/README.md) |
| Maker platforms | Arduino | Not for this chip | No core found 17 Oct 2026; only Energia-era TI cores exist (MSP430, MSP432, Tiva) | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | PlatformIO | Not for this chip | None in the registry 17 Oct 2026; its only TI platform is MSP430 | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | MicroPython | Not for this chip | Needs Zephyr first; upstream has no AM263P board | [`am263p/RESULTS-am263p.md`](../../../am263p/RESULTS-am263p.md) |
| Maker platforms | Rust (embassy) | Not for this chip | No crate found 17 Oct 2026; embassy-mspm0 covers MSPM0 only | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Smart home | Matter | Not for this chip | No radio on the chip |  |
| Smart home | Thread | Not for this chip | No radio on the chip |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [am263p](../../../data/results/am263p.csv) | 200 | measured 181, waiting 9, not_run 5, not_supported 2, failed 2, not_applicable 1 |
