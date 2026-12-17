# CANopenNode on the LP-MSPM33C321A: what an assistant should know before running it

Short answer: the LP-MSPM0G3519 port's driver, dictionary and host script run on this board unchanged; only the SysConfig file and the compiler flags differ. Every line comes from a run in this folder; the log is in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0 (`logs/versions.txt`).

- Build with `bash ports/canopennode-mspm33/build.sh`; it reads the driver, dictionary and `main.c` from `ports/canopennode/board/` and builds 30.7 kB of flash and 10.9 kB of RAM in about 6 s (`logs/size.txt`, `logs/clock.txt`).
- The MCAN driver needed no change and no name shim: the MSPM33 DriverLib has the MSPM0 MCAN call names and SysConfig writes the same macro names (`logs/compile-warnings.txt` has no `error:` line; `logs/run1.txt`, 21 of 21 checks, 3 runs).
- CAN clock is the 40 MHz crystal (`SYSCTL.CANCLKSource = "HFCLK"`, `board/canopen.syscfg`) and the CPU runs at 32 MHz; CAN pins PA26 and PA27 are never configured because `build.sh` removes the two pin-mux calls (`logs/clock.txt`, last lines).
- The image is plain, with no TrustZone split, linked at the secure addresses: SDK startup file, the SysConfig linker file with flash at 0x10000000 and SRAM at 0x30000000; `BCR_CONFIG` and `BSL_CONFIG` show 0 bytes used (`logs/sections.txt`).
- Run `python3 tools/preflight_image.py mspm33c321a <image>` first; it printed `SAFE` (`logs/preflight.log`; again on a rebuild with the same bytes, `logs/preflight-rebuild.txt`).
- Back up, flash and restore with `frl backup`, `frl flash`, `frl restore`, the backup read the main flash twice with sha256 `4a42ea30971979f7` (`logs/backup.txt`, `logs/flash.txt`, `logs/restore.txt`).
- `frl restore` finished on the first attempt and a later read matched the backup (`logs/restore.txt`). `frl flash` wrote the 30.7 kB image in 7.0 s (`logs/flash.txt`).
- Run the host script from `ports/canopennode/host/canopen_test.py` on the probe's second serial port, the one ending in 1 (`mspm33c321a/FAQ.md`); it resets the board with `reboot`; the run time was not saved (`logs/run1.txt`).
- SDO round trip is 677 us for a read and for a write at 32 MHz; classic frames 4,168 a second at 500 kbit/s; FD 13,384 at 500 kbit/s with 10 Mbit/s data (`logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt`).
- The tick runs about 0.6 % fast: Mac-clock heartbeat mean 248.4 to 248.6 ms against 250.0 ms on the board clock (`logs/run1.txt` to `logs/run3.txt`). The cause is suspected, not measured on this unit: the internal 32 MHz oscillator with its frequency correction loop off, as on the G3519.
- Loopback only: the LaunchPad has no CAN transceiver, so nothing here says how a bus behaves (`board/canopen.syscfg` sets `loopbackMode` internal).
