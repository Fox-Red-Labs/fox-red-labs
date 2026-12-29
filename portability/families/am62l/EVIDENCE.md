# AM62L (TMDS62LEVM): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `am62l-evm`.

Counts: 2 ports, 4 cross-chip tests, 3 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| TI's Jailhouse hypervisor on the AM62L: bare-metal and Linux cells beside Linux | Works | am62l-evm | TI's documented Jailhouse flow from Linux SDK 12.01.00.05.03 ran as written on the AM62L EVM: the hypervisor enabled in 0.27 s, the uart and gic demo cells printed within a second, and a second Linux reached a login about 20 s after its cell started. | [`docs/experiments/2026-10-22-am62l-jailhouse.md`](../../../docs/experiments/2026-10-22-am62l-jailhouse.md) | [am62l-evm](../../../data/results/am62l-evm.csv) 40 |
| Zephyr on the AM62L's Cortex-A53: from on-chip SRAM, and on one core beside Linux | Works | am62l-evm | Zephyr's upstream am62l_evm board runs with no DDR, no TF-A and no TIFS: a 124 kB hello world in the 144 kB of on-chip SRAM, started over JTAG at EL3. A second build runs on A53 core 1 from DDR, started by a PSCI call from U-Boot, and keeps ticking while Linux boots and runs on core 0 with no hypervisor. | [`docs/experiments/2026-10-21-am62l-sram-zephyr.md`](../../../docs/experiments/2026-10-21-am62l-sram-zephyr.md) | [am62l-evm](../../../data/results/am62l-evm.csv) 2 |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X53 | in | Plain C app, per-layer glue | MSPM0L1306 (three-ways app) | 11 boards: G5187, G3519, C1104, MSPM33C321A, AM13E230, CC35X1, CC2755P10, CC2340R5, F2800137, AM62L (plus the L1306 rerun) | One application file (portability/three-ways/common/app.c: ADC average, a console line, LED toggle, once a second), unchanged, on each board through its cheapest layer | Works | Works | 11 tried: 11 unchanged, 11 with glue; behavior verified | yes | [`portability/three-ways/README.md`](../../../portability/three-ways/README.md) |
| X56 | out | Plain C app, per-layer glue | AM62L (TMDS62LEVM, Linux sysfs glue) | BeagleY-AI (AM67A, Linux) | The three-ways app (portability/three-ways/common/app.c) with the AM62L's glue_linux.c, both unchanged, built with the board's own gcc and run for 14 s | Works | Works | 1 tried: 1 unchanged, 1 with glue, 0 after edits; behavior verified | yes | [`portability/families/am67a/README.md`](../../../portability/families/am67a/README.md) |
| X57 | out | Linux user space, AM62L apps | AM62L (TMDS62LEVM) | BeagleY-AI (AM67A, Linux) | AM62L Linux sources rebuilt on the BeagleY-AI with no edits: the LSE-atomics trap library (lse_trap.c, test_lse.c, test_patch.c) and moonlight-embedded (am62l-evm/moonlight/build.sh) | Works | Works | 2 tried: 2 unchanged, 0 with glue, 0 after edits; behavior verified | yes | [`portability/families/am67a/EVIDENCE.md`](../../../portability/families/am67a/EVIDENCE.md) |
| X64 | out | Plain C app, per-layer glue | AM62L (TMDS62LEVM, Linux sysfs glue) | BeagleY-AI MCU R5F (AM67A, Zephyr, loaded from Linux) | The three-ways app (portability/three-ways/common/app.c, unchanged) with a new Zephyr glue file (zephyr/src/glue_zephyr_r5f.c) on the upstream Zephyr board beagley_ai/j722s/mcu_r5f0_0, loaded into the MCU R5F by remoteproc and read from a trace buffer for 15.5 s | Works | Works | 1 tried: 1 unchanged, 1 with glue, 0 after edits; behavior verified | yes | [`portability/families/am67a/README.md`](../../../portability/families/am67a/README.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Ways to build and flash | Renode (simulate before silicon) | Works | Bare-EL3 Zephyr hello world booted and printed on UART0 in Renode 1.17.0 before the board arrived; 6 translation tables were too few, 8 work | [`docs/guides/simulate-before-silicon.md`](../../../docs/guides/simulate-before-silicon.md) |
| Operating systems | Linux | Works | TI SDK 12.01 (Arago, kernel 6.18) with Docker 29.3, Python 3.14, Node 22 | [`am62l-evm/linux-apps/README.md`](../../../am62l-evm/linux-apps/README.md) |
| Smart home | Home Assistant | Works | Container 2026.10.4 ran; an MQTT sensor appeared (557 MiB, 67.7 s to first answer) | [`am62l-evm/linux-apps/README.md`](../../../am62l-evm/linux-apps/README.md) |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [am62l-evm](../../../data/results/am62l-evm.csv) | 366 | measured 341, not_run 12, failed 7, not_supported 5, waiting 1 |
