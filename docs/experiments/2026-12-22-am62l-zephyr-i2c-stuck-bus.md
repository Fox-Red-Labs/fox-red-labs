<!-- experiment
id: E382
board: TMDS62LEVM (AM62L evaluation module)
date: 2026-12-22
status: in progress
reached: board
line: After a Zephyr image reboots the AM62L in the middle of an EEPROM read, the EEPROM holds SDA low and every I2C read on main_i2c0 fails with -116 (ETIMEDOUT) until something clocks the bus free. The old polled i2c_omap driver frees it in about 101 ms with CONFIG_I2C_BUS_RECOVERY=y (3 of 3). The current interrupt-driven driver (Zephyr main 69b0171c0427) never runs its recovery, even with that option set (3 of 3): each read waits the full 1 s message timeout. A patch that follows Linux's wait for a valid busy bit recovered the bus in 1 of 3 runs on the board (101,700 us), so it is not yet a fix.
stop: The patch recovers the bus in only 1 of 3 runs with recovery on; why the other two wait the full 1 s is not found, so the issue is held
page: none
-->
# Why does I2C on the AM62L EVM return -116 after a Zephyr reboot, and does the driver recover the bus?

Terms: [vocab](../vocab.md) (I2C, SDA, SCL, PSCI). Board notes: [AM62L FAQ](../../am62l-evm/FAQ.md).

## Question

Five of six I2C test runs on the TMDS62LEVM failed with `-116` when the Zephyr image started right after the previous image's own PSCI cold reboot, and passed when it started after a Linux boot. Is the bus stuck, is a pad left in the wrong state, or is bus recovery missing in the Zephyr `i2c_omap` driver?

## Setup

- TMDS62LEVM, Zephyr on A53 core 0 loaded into DDR from U-Boot, `main_i2c0` at 0x20000000 with the board's 24C512 EEPROM at 0x51.
- Stall maker: the `i2c_probe` image from the 121601 test on the older polled driver (Zephyr 86dd2f3b). It ends in a read of 129 bytes that times out (`rc=-116` after 100.5 ms), and then the image reboots the SoC through PSCI 95 s after start.
- Diagnostic image (`test/i2c_diag` in the 121601 evidence folder): prints the controller registers (`IRQSTATUS_RAW` 0x24, `IRQSTATUS` 0x28, `CON` 0xA4, `SYSTEST` 0xBC) and both pad registers, reads the two bus lines in the controller's loopback test mode, then reads 8 bytes at offset 0 twice. Built as is (recovery off, the default) and with `CONFIG_I2C_BUS_RECOVERY=y` (which turns on `CONFIG_I2C_OMAP_BUS_RECOVERY`). The image reboots through PSCI 20 s after start.
- Each cycle: stall maker, then diagnostic runs, every image loaded right after the previous image's own reboot (no Linux in between). Three cycles per driver.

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

### Interrupt-driven driver (Zephyr main 69b0171c0427): recovery never runs

| Run after the stall | Read of 8 bytes | Second read |
|---|---|---|
| recovery off | `rc=-116`, 1,000,100 us | `rc=-116` |
| recovery off, again | `rc=-116`, 1,000,100 us | `rc=-116` |
| recovery on | `rc=-116`, 1,000,100 us | `rc=-116` |

3 of 3 cycles identical. With recovery on, the read takes exactly the 1 s message timeout and no 100 ms busy wait, so the recovery path is never entered. The registers after the failed read still show bus busy and SDA low.

On a free bus, main's driver reads the same 8 bytes in 1,200 us, and main's own `i2c_probe` passes every read of the 121601 test (it does not stall at 128 bytes the way the polled driver did), so on main the stall maker has to be the older image.

### Why main skips the check

In main, `i2c_omap_wait_for_bb()` returns 0 at once while `data->bb_valid` is false, and `i2c_omap_reset()` sets it false. The reset runs at init and in every timeout path. So the first transfer after boot, and the first after every timeout, starts on the held bus without looking at the busy bit, waits 1 s for an interrupt that never comes, resets the controller and returns `-ETIMEDOUT`. The check came in with commit 19c469c492b ("drivers: i2c: omap: use raw IRQ status for polling", 2026-10-11). Linux's `i2c-omap` has the same flag but, while it is false, waits in `omap_i2c_wait_for_bb_valid()`: it watches the busy and bus-free bits and the two line levels in `SYSTEST`, and calls bus recovery if a line stays low.

### A fix, tested on the board

Idea: follow Linux. While `bb_valid` is false, `i2c_omap_wait_for_bb()` looks at the lines instead of returning. Both lines high with the busy or bus-free bit seen, or for 10 ms, means free; a line low for the 100 ms timeout calls the recovery (or, with recovery off, resets the controller and returns `-ETIMEDOUT`).

**First try, failed.** The first patch trusted a latched bus-free bit to declare the bus free. On the stuck bus the read returned `-116` at 1,000,100 us with recovery on and with it off (`diag-main-fix/`), the same as unpatched main.

**Debug run.** The same patch with `printk` added (`diag-main-fixdbg/`, 2 runs): the first run recovered, `rc=0` in 116,400 us; the second failed, `rc=-116` in 1,015,900 us. The result changed from run to run with the same image, so timing decides it.

**Final patch (`fix-bb-valid.patch`).** Line-level only: both `SYSTEST` line bits high, and then `IRQSTATUS_RAW` BB or BF seen, or the lines free for 10 ms. The patch is in the issue draft.

**Results, patch with recovery on** (`diag-main-fix2/`, 3 cycles; a stall maker run first, then the patched image):

| Cycle | Before the read | Read of 8 bytes | Time | Second read |
|---|---|---|---|---|
| 1 | raw 0x00001000, `SYSTEST` 0x000001a0 | `rc=-116` | 1,000,100 us | `rc=-116` |
| 2 | raw 0x00001000, `SYSTEST` 0x000001a0 | `rc=0`, `aa5533ee01fc0010` | 101,700 us | not run |
| 3 | raw 0x00001000, `SYSTEST` 0x000001a0 | `rc=-116` | 1,000,100 us | `rc=0` |

All three cycles started on a stuck bus, so all three count. Cycle 2 shows the wanted path: 100 ms of waiting, recovery, then the read. Cycles 1 and 3 waited the full 1 s message timeout and never took that path. In cycle 3 the second read passed after the first one failed; in cycle 1 it did not. The cause is not found.

**Results, patch with recovery off** (same cycles, each started on a stuck bus): the read returned `rc=-116` at 1,000,100 us in 3 of 3 cycles, and the second read returned `rc=-116` in 3 of 3. The expected `-ETIMEDOUT` after about 100 ms did not appear; the wait is again the full 1 s, as on unpatched main.

**Verdict.** The patch recovered the bus in 1 of 3 runs on this board, and the first read failed in 2 of 3. It is a lead, not a fix. The patch's "Bus held low" error line printed in none of the 6 patched runs, and the images set no `CONFIG_LOG` option, so the logs cannot show which branch ran. The next try builds with `CONFIG_LOG=y` and `CONFIG_I2C_LOG_LEVEL_DBG=y` before any change to the patch.

## Why the earlier runs looked random

U-Boot on this board does not touch `main_i2c0`, and Linux's `i2c-omap` recovers a held bus at boot. So a test that starts after Linux finds a free bus, and a test that starts right after a Zephyr image's own reboot inherits whatever that image left. The five failures of six were the runs that started after a Zephyr reboot.

## If you see this

If an I2C read on `main_i2c0` returns `-116` right after a Zephyr image rebooted the board: the bus is held by the EEPROM. On a Zephyr tree from before 2026-10-11, set `CONFIG_I2C_BUS_RECOVERY=y`. On current main that is not enough (see above), and the tested patch frees the bus in only 1 of 3 runs; boot Linux once, or power-cycle the board, to free the bus.

## Limits

One board, one target (the 24C512 at 0x51), one way of making the stall (a PSCI cold reboot during a read). Not tried: a stuck bus on the other I2C controllers, the RTIO build of the driver (`CONFIG_I2C_RTIO`), a reset by the watchdog.

## Evidence

All logs are in `docs/research/forum-queue/evidence/2026-12-21-other-zephyr-121601/board/`: `diag/` (polled driver, 15 runs), `diag-main/` (main on a free bus), `diag-main-stuck/` (main after the stall maker, 15 runs), `diag-main-fix/`, `diag-main-fixdbg/` and `diag-main-fix2/` (the fix tests). Source of the diagnostic image: `test/i2c_diag/`.
