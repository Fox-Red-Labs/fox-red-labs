# CANopenNode on the LP-MSPM0G3507: errors and what to do

Terms: [docs/vocab.md](../../docs/vocab.md), [README](README.md), [AGENTS.md](AGENTS.md). Each answer names the log it comes from. Checked 2026-12-13.

### SysConfig stops with `error: UDIV(/ti/clockTree/divider.js) divideValue: ULPCLK is limited to below 40MHz.` when asked for 80 MHz.

With `PLL_PDIV` 2 and `PLL_QDIV` 10, `PLL_CLK2X_DIV` 2 gives the error with "Frequency is currently 80MHz" and `PLL_CLK2X_DIV` 1 gives it with 160MHz (both with `UDIV` 2; `logs/sysconfig-clock-errors.txt`). Set `PLL_CLK2X_DIV` 4 (and `SYSPLL_CLK2XDiv` 4), `UDIV` 2, and remove `forceDefaultClkConfig`; `UDIV` 3 gives `error: UDIV(/ti/clockTree/divider.js) divideValue: MSPM0G does not support UDIV value of 3.` (`logs/sysconfig-clock-errors.txt`). `board/canopen-80mhz.syscfg` builds (`logs/size-80mhz.txt`) and `CPUCLK_FREQ` reads 80000000 (`logs/cpuclk.txt`).

### At 80 MHz the heartbeat comes every 11 ms and the check prints `FAIL heartbeat period over 30 s`.

The microsecond counter in the G3519 `main.c` is `(31999U - v) / 32U`, which assumes a 32 MHz SysTick; at 80 MHz `v` counts to 79,999 and the difference wraps, so the stack's clock jumps. Build with this folder's `build.sh`, which rewrites it to follow `CPUCLK_FREQ`. Failed run: `logs/run-80mhz-before-micros-fix.txt` (3 lines); fixed run: `logs/run-80mhz.txt` (21 of 21). The 32 MHz image's raw bytes are the same with either `main.c` (`logs/objcopy-compare.txt`).

### `frl restore` prints `FRL-E099 FAILED: RuntimeError: target halted` and `Error: [mspm0x.cpu] error executing cortex_m crc algorithm`.

OpenOCD's own verify (a CRC routine run on the chip) fails on this board while the flash can be exact; the G3507 `AGENTS.md` lists the same message as `FRL-E032` for a flash. Do not trust or dismiss it: read the flash again with `frl backup` and compare it with the saved `main-flash.bin`. After this restore the new read had sha256 `6f4cf7d628ae8cb3`, the same as the first backup, and `cmp` of the two files was equal (`logs/restore.txt`).

### `frl flash` took 47.9 s for the 80 MHz image, against 7.9 s for the first image.

The 80 MHz image is 1.1 kB larger and went onto a chip that already held the other image; the cause was not found. A further slow write of about 48.6 s was seen and its output was not saved. The write ended with `OK: programmed and read back` (`logs/flash.txt`, `logs/flash-80mhz.txt`).

### `python3 -c "import serial"` says `ModuleNotFoundError: No module named 'serial'`.

pyserial is not installed for that Python. `python3 -m venv venv && venv/bin/pip install pyserial`, then run the host script with `venv/bin/python3` (`logs/run1.txt` was captured that way).

### The board runs the old image after a flash.

The host script resets the board itself with the `reboot` console command, and the first line (`BOOT t=15 node=10`) is its first check. If no `BOOT` line arrives, open the probe's port ending in 1, not the one ending in 4 (`logs/run1.txt`, line 1).
