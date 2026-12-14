# probe-rs 0.32.0 and pyOCD 0.47.0 on the LP-MSPM0L1306, 2026-12-11

Evidence for experiment E368 ([write-up](../../../docs/experiments/2026-12-11-mspm0l1306-probe-rs-pyocd.md)).

Host: Apple M5 Pro, macOS 26.5.1. Board: LP-MSPM0L1306 through its own XDS110 (CMSIS-DAP, firmware 3.0.0.43). Both tools are arm64 builds: probe-rs 0.32.0 from its GitHub release (archive checked against the published sha256), pyOCD 0.47.0 from PyPI in its own virtual environment. Image: TI's `gpio_toggle_output` with the pattern 150, 150, 150, 900 ms, 440 bytes at address 0, main flash only.

| File | What it holds |
|---|---|
| `01-backup.log` | 64 kB of main flash read twice with OpenOCD, identical |
| `02-probe-rs-info.log` | `probe-rs info`: "ignoring --chip option", then "The connected chip could not automatically be determined", exit 1 |
| `03-probe-rs-read.log` | `probe-rs read b32 0x0 64`: 64 of 64 words equal to the backup |
| `04-probe-rs-download.log` | `probe-rs download --verify`, three times: 0.85, 0.67 and 0.67 s by the tool, 1.33, 0.93 and 0.91 s for the whole command; after each, the LED pin check by OpenOCD passed |
| `05-check-after-probe-rs.log` | The pin check after the first download |
| `06-pyocd-pack.log`, `06b-pyocd-pack-retry.log` | `pyocd pack install mspm0l1306` exits 0 twice and `pyocd pack show` lists no TI pack |
| `06c-pack-url.log` | The pack address in pyOCD's index answers after two redirects, 535 kB |
| `07-pyocd-connect.log` | Without the pack: "Target type mspm0l1306 not recognized" |
| `07b-pyocd-connect-with-pack.log` | With the pack file passed by `--pack`: the target is listed, then "No cores were discovered!", exit 4 |
| `07c-pyocd-verbose.log` | One verbose run: the debug port answers (DP IDR 0x6ba02477), one AHB-AP and four other access ports are found, then no core |
| `08-restore.log` | Backup written back with OpenOCD; read-back sha256 matches |

Result against the expectation:

| Point | Result |
|---|---|
| 1. `probe-rs info` lists the core | Miss: the command ignores the chip name and does not identify the chip |
| 2. probe-rs read equals the backup | Met, 64 of 64 words |
| 3. probe-rs download with verify, guess 1 to 3 s | Met and faster: 0.67 to 0.85 s, 3 of 3 |
| 4. LED pattern after the download | Met, 3 of 3. The pin check's own connect includes a reset, so this does not test the open report that the chip cannot be reset after a download |
| 5. pyOCD installs the pack | Miss: exit 0, nothing installed |
| 6. pyOCD connect fails with "no cores" | Met: the outside report reproduces |
| 7. pyOCD write | Not tried, as the expectation said |

Added 2026-12-12, read only (xPack OpenOCD 0.12.0-7, the board kept its image): `09-ap-registers-2026-12-12-run1.log` to `-run3.log` read IDR, BASE and CFG of access ports 0 to 4, three times the same: AP0 IDR 0x84770001, BASE 0xF0000002, CFG 0; AP1 to AP4 BASE and CFG 0. `10-rom-table-2026-12-12.log` reads memory through AP0 with the core halted: a ROM table at 0xF0000000 (component ID 0xB105100D) whose first entry leads to the Cortex-M0+ table at 0xE00FF000; CPUID 0x410CC601. pyOCD was not rerun and no pyOCD change was tested.

Only the first download changed what the board ran; the second and third wrote the same image again.
Limits: one board, one probe, one Mac. Home and scratch folder names in the logs are shortened to `~`, and the probe's serial is written `<probe serial>`.
