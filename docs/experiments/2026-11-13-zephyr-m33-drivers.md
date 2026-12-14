<!-- experiment
id: E344
board: LP-MSPM33C321A
date: 2026-11-13
status: in progress
reached: run
line: Zephyr's UART console and GPIO run on an LP-MSPM33C321A from open TI pull requests, the I2C read hang is fixed (a read with no device now returns -EIO at once, on two boards; not timed, the timeout constant is 100 ms), and two of Zephyr's GPIO test cases pass on the board; the loopback suites wait for wires, and counter, PWM, flash and ADC have no driver that builds.
stop: run
-->
# Which Zephyr drivers run on the LP-MSPM33C321A, LP-AM13E230 and CC2755P10, and why did MSPM33 I2C reads hang?

**Short answer.** The MSPM33 has a working console UART and GPIO in Zephyr only through open TI pull requests, and its I2C read hang was a missing error check: the driver never looked at the NACK flag and had no timeout. With a 40-line fix, reads and writes to an absent device return -5 at once on both boards (not timed; the timeout constant is 100 ms). The console and GPIO ran on one board. Two of Zephyr's GPIO test cases pass; everything that needs a loopback wire waits for one bench visit. Counter, PWM and watchdog fail to build on the MSPM33 because their drivers include MSPM0 DriverLib headers; flash, ADC, entropy and hwinfo do not exist. The LP-AM13E230 printed nothing from the same UART driver and then stopped answering the debugger. The CC2755P10 has no upstream SoC.

Terms: [vocab](../vocab.md). Run 2026-11-13, Intel Mac, Zephyr `main` `1405adc9a` plus pull requests 110526 and 118511, GCC 12.2. Folder with scripts, fix and logs: [portability/zephyr-drivers/m33/](../../portability/zephyr-drivers/m33/README.md).

## 1. Question

Can Zephyr drivers and test suites, written for other vendors' Cortex-M33 chips, run on TI's M33 parts, and which blocks are missing?

## 2. Vendor position

Zephyr main lists the LP-MSPM33C321A with UART, GPIO, pinctrl and I2C as supported (`boards/ti/lp_mspm33c321a/lp_mspm33c321a.yaml`), but main's board file has flash, RAM, clocks and a CRC node. The drivers are in open pull requests by TI engineers. No Zephyr SoC exists for the CC2755P10.

## 3. What was tried

Built the tree with the I2C and GPIO pull requests, flashed with `frl flash` after a verified backup, read the console, and ran Zephyr's `gpio_basic_api` suite through twister on the board (a flash command that calls `frl flash`). An I2C probe app scanned and read address 0x44. The same tree built `hello_world` for the LP-AM13E230.

## 4. How far it got

| Item | Result |
|---|---|
| MSPM33 `hello_world`, probe <probe serial> | Banner and greeting on the UNICOMM12 console |
| MSPM33 `gpio_basic_api` (twister, hardware) | 2 passed (`gpio_config_trigger`, `gpio_config_twice_trigger`), 1 failed (`gpio_port`: a one-pin loopback cannot work, it needs PB0 to PB1), 4 blocked behind it |
| MSPM33 I2C before the fix | Zero-byte write returned success for all 112 addresses; a read hung the console |
| MSPM33 I2C after the fix | 1-byte scan finds nothing; write, read, write_read return -5 immediately; same on two LP-MSPM33C321A boards |
| MSPM33 counter, PWM, watchdog | Devicetree nodes added from pull request 119487 by hand; the build fails at `ti/driverlib/dl_timera.h`: the shared drivers use MSPM0 DriverLib that `hal_ti` has no M33 copy of |
| AM13 `hello_world` (same UART pull request) | Built (15.7 kB); programmed and read back; no console output; afterwards DSLite and frl cannot attach (-615) |
| CC2755P10 | No upstream SoC; not started |

## 5. The line

- **I2C hang.** `i2c_ti_unicomm.c` polls the receive FIFO forever and ignores the controller's error bit. Waits now end on NACK (`-EIO`) or after 100 ms (`-ETIMEDOUT`). A read that returns data was not shown: nothing answered at 0x44 on either board.
- **Zero-length writes.** The non-advanced UNICOMM mode (the one on UNICOMM13_0 and the BoosterPack pins) cannot send an address-only frame, so Zephyr's usual zero-byte scan write is meaningless there; the probe scans with 1-byte reads.
- **Counter, PWM, watchdog.** Upstream's MSPM0 drivers are reused for the M33 in pull requests, but they call DriverLib functions. Until `hal_ti` carries the M33 DriverLib, these builds fail; MSPM33 HSADC and flash need new drivers.
- **AM13.** The image flashed and the debug port then refused SWD (-615). It is the same state the board's FAQ lists for an image that sleeps; not traced.
- **Twister recipe.** The TI board files need `cross-compile` in their toolchain list and `--force-platform` before twister selects anything.

## 6. Next moves

- Bench visit (one ask): wire PB0 to PB1; PB12 to PB13 and PB14 to PB28 (UART); PB0 to PB12 and PB1 to PB13 (I2C target); PA8 to PB6 (PWM), then run `gpio_basic_api`, `uart_elementary`, `i2c_target_api`; seat the Education BoosterPack for a successful read; recover the AM13 (hold S5, tap S1, release S5).
- Add the MSPM33 DriverLib to a `hal_ti` fork for the counter, PWM and watchdog builds, then write the flash controller and HSADC drivers.
- Trace why the AM13 image silences the debug port.

## 7. Limits

One run of each step. The UART, GPIO and I2C drivers are other people's open work moved by hand; the NACK fix is ours and not sent. The I2C success path, SPI, counter, PWM, watchdog, flash, ADC, entropy and hwinfo were not run on any M33. No upstream pull request was opened yet; TI's contribution policy is checked first.
