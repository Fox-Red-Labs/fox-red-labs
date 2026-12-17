# CANopenNode on the LP-MSPM0G3507: what an assistant should know before running it

Short answer: the LP-MSPM0G3519 port's driver, dictionary and host script run on this board unchanged; only the SysConfig file differs, and the 80 MHz clock needs the microsecond count in `main.c` to follow `CPUCLK_FREQ`. Every line comes from a run in this folder; the log is in brackets. Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [FAQ](FAQ.md). Checked 2026-12-13 with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0 (`logs/versions.txt`).

- Build with `bash ports/canopennode-g3507/build.sh`; it reads the driver, dictionary and `main.c` from `ports/canopennode/board/` and builds 31.5 kB of flash and 10.9 kB of RAM (`logs/size.txt`).
- The MCAN driver needed no change: CAN clock 40 MHz from the crystal, PA12 TX, PA13 RX, message RAM layout as on the G3519 (`logs/run1.txt`, 21 of 21 checks, 3 runs).
- Back up, flash and restore with `frl backup`, `frl flash`, `frl restore`; after the restore the main flash read twice with the same sha256 `6f4cf7d628ae8cb3` and `cmp` against the first backup was equal (`logs/restore.txt`).
- `frl restore` can report `FRL-E099 FAILED: RuntimeError: target halted` while the flash is exact; read it back and compare (`logs/restore.txt`).
- Run the host script from `ports/canopennode/host/canopen_test.py` on the probe's port ending in 1; it resets the board with `reboot` and takes a few minutes (`logs/run1.txt`).
- At 80 MHz set `PLL_CLK2X_DIV` 4, `UDIV` 2 and drop `forceDefaultClkConfig`; `CPUCLK_FREQ` reads 80000000 (`logs/cpuclk.txt`, `board/canopen-80mhz.syscfg`).
- The G3519 `main.c` hard-codes 32 MHz in `micros()`; at 80 MHz it gave a heartbeat every 11 ms until rewritten (`logs/run-80mhz-before-micros-fix.txt`, `logs/run-80mhz.txt`).
- The tick on this unit runs 0.97 % fast against the Mac clock; heartbeat 247.6 ms for a 250 ms producer, classic frames 4,153 a second against 4,169 on the G3519 (`logs/run1.txt`).
- SDO round trip is 797 us (read) and 850 us (write) at 32 MHz, and 628 us and 621 us at 80 MHz (`logs/run1.txt`, `logs/run-80mhz.txt`).
- Loopback only: the LaunchPad has no CAN transceiver, so nothing here says how a bus behaves (`logs/run1.txt`, `board/canopen.syscfg` sets `loopbackMode` internal).
