# TDA4 Linux (SK-TDA4VM): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `tda4`.

Counts: 3 ports, 2 cross-chip tests, 14 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| A radar frame parser on the LP-AM13E230 and SK-TDA4VM | Works | tda4 | A radar frame parser in 882 bytes of C gives the same output on the LP-AM13E230 and SK-TDA4VM as the Mac parser. | [`docs/experiments/2026-10-09-am13e230-radar-host-parser.md`](../../../docs/experiments/2026-10-09-am13e230-radar-host-parser.md) | _tda4 none_ |
| An MSPM0 FFT example on the SK-TDA4VM | Works | tda4 | TI's MSPM0 FFT example runs unedited on the SK-TDA4VM and prints the same peak as on an R5F core and on a Mac. | [`portability/everywhere/host-fft/README.md`](../../../portability/everywhere/host-fft/README.md) | _tda4 none_ |
| NVIDIA Holoscan's camera graph on the SK-TDA4VM | Could work | tda4 | NVIDIA Holoscan needs CUDA, so its camera graph is rebuilt from TI parts on the SK-TDA4VM: YOLOX-s pose takes 13.8 ms on the C7x accelerator. | [`docs/experiments/2026-10-09-tda4-holoscan-graph.md`](../../../docs/experiments/2026-10-09-tda4-holoscan-graph.md) | _tda4 none_ |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X33 | in | Plain C | MSPM0G3519 | TDA4VM | TI's cmsis_dsp_fft_q15 example (MSPM0 SDK) built with the SK-TDA4VM's own gcc on its Linux (Cortex-A72, aarch64), app unchanged, a 14-line CMSIS-core stand-in and an 11-line host harness | Works | Works | 1 tried: 1 with glue; behavior verified | yes | [`portability/everywhere/host-fft/README.md`](../../../portability/everywhere/host-fft/README.md) |
| X34 | in | Plain C | AM13E230 | TDA4VM | The IWRL6432 radar frame parser written for the LP-AM13E230 (am13e230/radar-parser) built with the SK-TDA4VM's gcc on its Linux A72 and run on a recorded 60 s radar capture | Works | Works | 1 tried: 1 unchanged; behavior verified | yes | [`portability/everywhere/host-radar/README.md`](../../../portability/everywhere/host-radar/README.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Not for this chip | Linux uses GCC |  |
| Compilers | GCC | Works | TI's MSPM0 FFT example ran on the A72 | [`site/portability-proven.html`](../../../site/portability-proven.html) |
| Compilers | IAR Embedded Workbench | Not for this chip | Linux builds use GCC |  |
| Compilers | Keil MDK | Not for this chip | Linux builds use GCC |  |
| Ways to build and flash | Terminal, no IDE | Works | Native gcc on the board | [`site/board-tda4.html`](../../../site/board-tda4.html) |
| Ways to build and flash | The frl tool | Not for this chip | Microcontroller tool; this board runs Linux |  |
| Operating systems | FreeRTOS | Not for this chip | Linux board; the R5F firmware is TI's, loaded by the bootloader |  |
| Operating systems | Zephyr | Not for this chip | Runs Linux |  |
| Operating systems | Linux | Works | Boots in 24 s; models on the C7x | [`site/project-linux-vision.html`](../../../site/project-linux-vision.html) |
| Maker platforms | ESPHome | Not for this chip | ESPHome builds firmware for chips; it does not run on this board's job |  |
| Maker platforms | Arduino | Not for this chip | Arduino is for microcontrollers |  |
| Maker platforms | PlatformIO | Not for this chip | PlatformIO is for microcontrollers |  |
| Smart home | Matter | Not for this chip | A host, not a radio device |  |
| Smart home | Thread | Not for this chip | A host, not a radio device |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [tda4](../../../data/results/tda4.csv) | 124 | measured 114, not_run 5, failed 4, not_applicable 1 |
