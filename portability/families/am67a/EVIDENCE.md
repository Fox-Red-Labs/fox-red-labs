# AM67A (BeagleY-AI): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `beagley-ai`.

Counts: 1 port, 4 cross-chip tests, 3 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| Zephyr on the BeagleY-AI's MCU R5F core, loaded by Linux, talking to Linux over RPMsg | Works | beagley-ai | Zephyr's upstream beagley_ai/j722s/mcu_r5f0_0 board runs a 28.1 kB image that Linux loads into the MCU Cortex-R5F with remoteproc (no flash write): the core is running 47 ms after the start command, an RPMsg echo channel shows up in Linux 87 ms after it, and a 16-byte message makes the round trip in 224 us (median of 1,000, p99 230 us). | [`docs/experiments/2026-11-14-beagley-ai-zephyr-r5f.md`](../../../docs/experiments/2026-11-14-beagley-ai-zephyr-r5f.md) | [beagley-ai](../../../data/results/beagley-ai.csv) 18 |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X56 | in | Plain C app, per-layer glue | AM62L (TMDS62LEVM, Linux sysfs glue) | BeagleY-AI (AM67A, Linux) | The three-ways app (portability/three-ways/common/app.c) with the AM62L's glue_linux.c, both unchanged, built with the board's own gcc and run for 14 s | Works | Works | 1 tried: 1 unchanged, 1 with glue, 0 after edits; behavior verified | yes | [`portability/families/am67a/README.md`](../../../portability/families/am67a/README.md) |
| X57 | in | Linux user space, AM62L apps | AM62L (TMDS62LEVM) | BeagleY-AI (AM67A, Linux) | AM62L Linux sources rebuilt on the BeagleY-AI with no edits: the LSE-atomics trap library (lse_trap.c, test_lse.c, test_patch.c) and moonlight-embedded (am62l-evm/moonlight/build.sh) | Works | Works | 2 tried: 2 unchanged, 0 with glue, 0 after edits; behavior verified | yes | [`portability/families/am67a/EVIDENCE.md`](../../../portability/families/am67a/EVIDENCE.md) |
| X58 | within | Run-time backend choice (inference and video) | BeagleY-AI, accelerator path (TIDL on the C7x, Wave5 decoder) | BeagleY-AI, Arm-cores-only path (CPU inference, software decode) | One app (bench/seam/app.py, 23 lines) with two glue calls that pick onnxruntime TIDL or CPU and GStreamer v4l2h264dec or avdec_h264 from environment variables, 100 frames of a 1280x768 H.264 clip, four combinations | Could work | Could work | 4 tried: 4 unchanged, 0 with glue, 0 after edits; ran | yes | _matrix row only_ |
| X64 | in | Plain C app, per-layer glue | AM62L (TMDS62LEVM, Linux sysfs glue) | BeagleY-AI MCU R5F (AM67A, Zephyr, loaded from Linux) | The three-ways app (portability/three-ways/common/app.c, unchanged) with a new Zephyr glue file (zephyr/src/glue_zephyr_r5f.c) on the upstream Zephyr board beagley_ai/j722s/mcu_r5f0_0, loaded into the MCU R5F by remoteproc and read from a trace buffer for 15.5 s | Works | Works | 1 tried: 1 unchanged, 1 with glue, 0 after edits; behavior verified | yes | [`portability/families/am67a/README.md`](../../../portability/families/am67a/README.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Ways to build and flash | Terminal, no IDE | Works | Native gcc 13.3 on the board built the portable app in 2.3 s |  |
| Operating systems | Linux | Works | BeagleBoard Edge AI 11.00.00.08 (Arago, kernel 6.12.33): models on the C7x, hardware video codec, Docker | [`beagley-ai/README.md`](../../../beagley-ai/README.md) |
| Smart home | Home Assistant | Works | Container started on the Arm cores; first HTTP answer at 52.7 s, 531 MB |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [beagley-ai](../../../data/results/beagley-ai.csv) | 365 | measured 341, failed 19, not_supported 2, computed 1, not_run 1, not_applicable 1 |
