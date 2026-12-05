# AM24x (LP-AM243): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `am243x`.

Counts: 2 ports, 0 cross-chip tests, 14 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| Post-quantum key exchange and signatures on seven boards: LP-CC1354P10-1, LP-EM-CC2340R5, LP-AM243, LP-MSPM0G3519, LP-MSPM33C321A, LP-EM-CC2755P10 and LP-MSPM0G5187 | Works | am243x | ML-KEM-768 key exchange and ML-DSA-44 signatures pass NIST's known-answer vectors on seven boards, from a 36 kB Cortex-M0+ to an 800 MHz Cortex-R5F; the LP-CC1354P10-1 also agrees a key with a Mac. | [`cc1354p10/pqc-join/README.md`](../../../cc1354p10/pqc-join/README.md) | _am243x none_ |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | am243x | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | [`ports/ulisp/README.md`](../../../ports/ulisp/README.md) | _am243x none_ |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| _none on record_ | | | | | | | | | | |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Works | TI Arm Clang 4.0.4.LTS: 163 of 194 SDK examples built, 82 of 121 first-core projects printed a pass; CoreMark 2,931 per core | [`site/benchmarks.html`](../../../site/benchmarks.html) |
| Compilers | GCC | Works | Zephyr SDK's GCC 14.3 built and ran hello_world and blinky on the first R5F core | [`data/results/am243x.csv`](../../../data/results/am243x.csv) |
| Ways to build and flash | Terminal, no IDE | Works | SDK makefiles and a RAM load from the terminal; blink 31 s, 15 examples built by prebuild.sh | [`site/board-am243x.html`](../../../site/board-am243x.html) |
| Operating systems | FreeRTOS | Works | TI's FreeRTOS IPC example ran: 3.19 us round trip with four partner cores | [`data/results/am243x.csv`](../../../data/results/am243x.csv) |
| Operating systems | Zephyr | Works | Upstream lp_am243/am2434/r5f0_0 hello_world and blinky run from RAM; the M4 blinky does not build | [`data/results/am243x.csv`](../../../data/results/am243x.csv) |
| Operating systems | Linux | Not for this chip | Microcontroller; no Linux port |  |
| Maker platforms | ESPHome | Not for this chip | No ESPHome platform; the platforms cover only CC23xx, CC27xx and CC35xx | [`ports/esphome-ti/README.md`](../../../ports/esphome-ti/README.md) |
| Maker platforms | Arduino | Not for this chip | No core found 17 Oct 2026; only Energia-era TI cores exist (MSP430, MSP432, Tiva) | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | PlatformIO | Not for this chip | None in the registry 17 Oct 2026; its only TI platform is MSP430 | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | Rust (embassy) | Not for this chip | No crate found 17 Oct 2026; embassy-mspm0 covers MSPM0 only | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Code from other ecosystems | Nordic BLE apps | Not for this chip | No radio on the chip |  |
| Code from other ecosystems | Wi-Fi provisioning over BLE | Not for this chip | No radio on the chip |  |
| Smart home | Matter | Not for this chip | No radio on the chip |  |
| Smart home | Thread | Not for this chip | No radio on the chip |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [am243x](../../../data/results/am243x.csv) | 121 | measured 104, not_supported 7, not_run 5, waiting 5 |
