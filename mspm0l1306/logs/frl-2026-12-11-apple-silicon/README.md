# Native Apple Silicon flash of the LP-MSPM0L1306, 2026-12-11

Evidence for experiment E365 ([write-up](../../../docs/experiments/2026-12-11-apple-silicon-native-flash.md)).

Host: Apple M5 Pro, macOS 26.5.1. Probe <probe serial> (XDS110 firmware 3.0.0.43), LP-MSPM0L1306, DEVICEID 0x1BB8202F.

| Tool | Version | Build |
|---|---|---|
| xPack OpenOCD | 0.12.0-7 (reports 0.12.0+dev-02228) | darwin-arm64, native; archive checked against the release's `.sha` file |
| Python | 3.9.6, `/usr/bin/python3` started with `arch -arm64` | arm64, native |
| TI Arm Clang | 5.1.1.LTS | x86_64, under Rosetta |
| SysConfig | 1.28.0 | x86_64, under Rosetta |
| MSPM0 SDK | 2.11.00.07 | source |

Commands, in order, from the repository root with `FRL_OPENOCD` set to the unpacked arm64 OpenOCD:

```
arch -arm64 /usr/bin/python3 tools/frl/frl.py --json identify --board mspm0l1306 --probe <probe serial>
arch -arm64 /usr/bin/python3 tools/frl/frl.py --json backup --board mspm0l1306 --probe <probe serial>
arch -arm64 /usr/bin/python3 tools/frl/frl.py --json run --board mspm0l1306 --probe <probe serial> --no-backup --project <folder>   (three times)
arch -arm64 /usr/bin/python3 tools/frl/frl.py --json restore <backup folder> --probe <probe serial>
arch -arm64 /usr/bin/python3 tools/frl/frl.py --json backup --board mspm0l1306 --probe <probe serial>
```

| File | What it holds |
|---|---|
| `EXPECTATION.txt` | Written before the first command |
| `01-identify.log` | Chip named behind the probe |
| `02-backup.log` | 64 kB of main flash read twice, identical, sha256 f43c4dc30978b634 |
| `03-run1.log` to `03-run3.log` | Build, write, read-back and pin check; `real` is the whole command by `/usr/bin/time` |
| `04-restore.log` | Backup written back; read-back sha256 matches |
| `05-readback.log` | A second read after the restore, same sha256 |
| `06-copy-block.log` | The write-up's copy block run as written in a native shell: 13 s from start to result, then a restore with a matching read-back |
| `07-host.txt` | Which programs are arm64 and which are x86_64, the probe's firmware string, and a count of the two error strings in every log (zero) |
| `steps.json` | Each run's steps, host and tool versions from the tool's own run record (`machine: arm64`) |

Result against the expectation: points 1, 2, 4 and 5 met. Point 3: the write was faster than guessed (0.6 to 0.7 s against about 1 s); the whole command with a backup took 13.8 s by the shell's clock (`06-copy-block.log`), inside the 13 to 14 s guessed, and 10.12 to 11.91 s with the backup skipped.

| Run | Build | Write and read-back | Whole command | Pin check |
|---|---|---|---|---|
| 1 | 2.9 s | 0.6 s | 10.12 s | 150, 149, 895 ms pattern matched |
| 2 | 2.9 s | 0.6 s | 10.26 s | matched |
| 3 | 4.1 s | 0.7 s | 11.91 s | matched |

Limits: one board, one probe, one Mac. The compiler and SysConfig ran under Rosetta, so this shows a native write path, not a Rosetta-free install. Home and scratch folder names in the logs are shortened to `~`, and the probe's serial is written `<probe serial>`.
