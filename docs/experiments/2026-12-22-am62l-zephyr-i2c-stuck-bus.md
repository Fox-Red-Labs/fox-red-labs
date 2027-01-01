<!-- experiment
id: E382
board: TMDS62LEVM (AM62L evaluation module)
date: 2026-12-22
status: works
reached: verified
line: After a reset in the middle of an EEPROM read on the AM62L EVM, the EEPROM can hold SDA low (19 of 27 resets), and the next Zephyr image's first I2C read on main_i2c0 fails with -116 (ETIMEDOUT). On Zephyr main 69b0171c0427 with CONFIG_I2C_BUS_RECOVERY=y the first read waits 1 s and fails and the second read recovers the bus (12 of 12). A patch that follows Linux's wait for a valid busy bit recovers it on the first read in 101.8 ms (7 of 7).
stop: none
page: none
-->
# Why does I2C on the AM62L EVM return `-116` after a Zephyr reboot, and does the driver recover the bus?

The EEPROM was cut off in the middle of a read and holds the data line low. With `CONFIG_I2C_BUS_RECOVERY=y` the driver recovers the bus; on Zephyr main 69b0171c0427 the first read still fails with `-116` and the second works.

Terms: [vocab](../vocab.md) (I2C). SDA and SCL are its data and clock lines. PSCI is the Arm firmware call used to reboot the chip. Board notes: [AM62L FAQ](../../am62l-evm/FAQ.md).

## Question

Of six I2C test runs on the TMDS62LEVM, the one started after a Linux boot passed, and the five started right after the previous Zephyr image's PSCI cold reboot failed with `-116`. Is the bus stuck, is a pad left in the wrong state, or is bus recovery missing in the Zephyr `i2c_omap` driver?

## Setup

- TMDS62LEVM, Zephyr on A53 core 0 loaded into DDR from U-Boot, `main_i2c0` at 0x20000000 with the board's 24C512 EEPROM at 0x51.
- Stall maker: the `i2c_probe` image from the 121601 test on the older polled driver (Zephyr 86dd2f3b). It ends in a read of 129 bytes that times out (`rc=-116` after 100.5 to 100.6 ms), and then the image reboots the SoC through PSCI 95 s after start.
- Diagnostic image (`test/i2c_diag` in the 121601 evidence folder): prints the controller registers (`IRQSTATUS_RAW` 0x24, `IRQSTATUS` 0x28, `CON` 0xA4, `SYSTEST` 0xBC) and both pad registers, reads the two bus lines in the controller's loopback test mode, then reads 8 bytes at offset 0 twice. The runs on main use a second version without the test-mode step (`test/i2c_diag_noprobe`). Built as is (recovery off, the default) and with `CONFIG_I2C_BUS_RECOVERY=y` (which turns on `CONFIG_I2C_OMAP_BUS_RECOVERY`). The image reboots through PSCI 20 s after start.
- Each cycle: stall maker, then diagnostic runs, every image loaded right after the previous image's own reboot (no Linux in between). Three cycles per driver.
- Runs: 2026-12-21 to 2026-12-31, Zephyr SDK 0.17.4, built on a Mac.

## What happened

### The bus is stuck: the EEPROM holds SDA low

After the stall maker's reboot, in 3 of 3 cycles on both drivers:

| Reading | Value |
|---|---|
| `IRQSTATUS_RAW` | 0x00001000 (bus busy set) |
| `SYSTEST` | 0x000001a0 (SCL in 1, SDA in 0) |
| Lines in test mode | SCL 1, SDA 0 |
| Pad registers (SCL, SDA) | 0x00060000, 0x00060000 |

The pad registers read the same value in every state, stuck or free, so the pads are not the cause. SCL is high and SDA is low, the shape of a target that was cut off in the middle of a byte and is waiting for clocks. The stuck state survives further PSCI cold reboots: a second diagnostic image right after the first finds the same registers.

### Polled driver (Zephyr 86dd2f3b): recovery works when it is turned on

| Run after the stall | Read of 8 bytes | Time |
|---|---|---|
| recovery off | `rc=-5` | 1,000,000 us |
| recovery off, again | `rc=-5`, then `rc=-116` on the second read | 1,000,000 us |
| recovery on | `rc=0`, `aa5533ee01fc0010` (the EEPROM's first 8 bytes) | 101,400 to 101,900 us |
| recovery off, after that | `rc=0` | 1,100 us |

3 of 3 cycles identical. The driver waits 100 ms on the busy bit, then runs its bit-bang recovery (`i2c_omap_recover_bus`, SCL toggled through `SYSTEST`), and the read goes through.

### Interrupt-driven driver (Zephyr main 69b0171c0427): the first read fails, the second recovers

These runs use a diagnostic image that only reads registers before the first transfer. Every run started on the held bus (`IRQSTATUS_RAW` 0x00001000, `SYSTEST` 0x000001a0), 3 of 3 the same for each row.

| Image | First read of 8 bytes | Time | Second read |
|---|---|---|---|
| main, recovery on | `rc=-116` | 1,000,100 us | `rc=0`, `aa5533ee01fc0010` |
| main with the patch, recovery on | `rc=0`, `aa5533ee01fc0010` | 101,700 to 101,800 us | `rc=0` |
| main with the patch, recovery off | `rc=-116` | 100,700 us | `rc=-116` |

On a free bus, main's driver reads the same 8 bytes in 1,100 to 1,200 us.

### A reset in the middle of a read

The runs above start from a bus held by failed long reads. A third image (`test/i2c_cut`) makes the case directly: it starts a 48-byte read and resets the chip from a timer 1.0, 2.5 or 4.3 ms later. The bus was held after 19 of 27 such resets; the EEPROM stops at a different bit each time, and only a 0 bit holds the line.

| Next image, recovery on | Bus at the start | First read | Runs |
|---|---|---|---|
| main | held | `rc=-116`, 1,000,100 us; the second read recovers | 12 of 12 |
| main with the patch | held | `rc=0`, 101,800 us | 7 of 7 |
| main | free | `rc=0`, 1,200 us | 1 of 1 |
| main with the patch | free | `rc=0`, 11,600 to 11,700 us | 7 of 7 |

With recovery off, main fails both reads on a held bus (3 of 3). On a free bus the patch adds about 10 ms to the first read after boot, because it waits until both lines have been high for 10 ms.

### Why the first read skips the check

In main, `i2c_omap_wait_for_bb()` returns 0 at once while `data->bb_valid` is false, and the reset at init sets it false. So the first transfer after boot starts on the held bus without looking at the busy bit, waits 1 s for an interrupt that never comes, resets the controller and returns `-ETIMEDOUT`. The driver sets `bb_valid` at the end of every transfer, failed or not, so the second transfer waits 100 ms on the busy bit and runs the recovery. The check came in with commit 19c469c492b ("drivers: i2c: omap: use raw IRQ status for polling", merged 2026-11-27). Linux's `i2c-omap` has the same flag but, while it is false, watches the busy and bus-free bits and the two line levels in `SYSTEST`, and calls bus recovery if a line stays low.

### The patch

While `bb_valid` is false, `i2c_omap_wait_for_bb()` looks at the lines instead of returning. Both lines high with the busy or bus-free bit seen, or for 10 ms, means free. A line low for the 100 ms timeout calls the recovery or, with recovery off, resets the controller and returns `-ETIMEDOUT`.

A diagnostic must not touch the bus before the first transfer. Switching the controller into its loopback test mode and back clocks the half-read EEPROM on by a bit; if that bit is a 1, both lines read high and the bus looks free.

## Why the earlier runs looked random

In these runs, a test that started after Linux found a free bus, and a test that started right after a Zephyr image's own reboot inherited whatever that image left. The five failures of six were the runs that started after a Zephyr reboot.

## If you see this

If the first I2C read on `main_i2c0` returns `-116` right after a Zephyr image rebooted the board, the EEPROM is holding the bus. Set `CONFIG_I2C_BUS_RECOVERY=y`. On a Zephyr tree from before commit 19c469c492b (merged 2026-11-27) the first read then succeeds after about 101 ms. On main 69b0171c0427 the first read still fails after 1 s, so do the read again: the second one recovers the bus. Booting Linux once also frees it.

## Limits

One board, one target (the 24C512 at 0x51), two ways of making the stall (failed long reads in an older build, and a PSCI cold reboot during a read). Not tried: polled mode on main, a stuck bus on the other I2C controllers, the RTIO build of the driver (`CONFIG_I2C_RTIO`), a reset by the watchdog.

## Evidence

Runs on main and with the patch: `docs/research/forum-queue/evidence/2026-12-31-zephyr-i2c-omap-stuck/` (`how.md`, `board/`, `test/`). Runs on the polled driver and on a free bus: `docs/research/forum-queue/evidence/2026-12-21-other-zephyr-121601/board/diag/` and `diag-main/`. Source of the first diagnostic image: `test/i2c_diag/` in that second folder.
