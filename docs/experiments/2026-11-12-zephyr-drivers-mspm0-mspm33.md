<!-- experiment
id: E333
board: LP-MSPM0G3519
date: 2026-11-12
status: in progress
reached: run
line: Four stock Zephyr samples ran on the LP-MSPM0G3519 with only a board overlay (ADC read, PWM fade, NVS, settings over NVS). The I2C sensor sample is built and waits for a BoosterPack, DMA memory-to-memory fails, and the LP-MSPM33C321A has no ADC, flash or working I2C read driver to wire.
stop: run
-->
# Do stock Zephyr samples for ADC, PWM, I2C, DMA and flash storage run on the TI MSPM0 and MSPM33?

**Short answer.** On the LP-MSPM0G3519, yes for four of seven. Zephyr's own `adc_dt`, `fade_led`, `nvs` and `settings` samples ran with nothing but a board overlay (and, for the settings sample, a three-line config fragment). The Zephyr `thermometer` sample for an I2C sensor builds and fails cleanly with no BoosterPack fitted; a sensor run waits for hands. The DMA memory-to-memory test builds and fails on the first transfer. The LP-MSPM33C321A could not be taken past a stub: Zephyr main has no ADC, flash or I2C-read driver for it, and its PWM pull request conflicts with the GPIO and I2C ones.

Terms: [vocab](../vocab.md). 1 kB = 1,024 bytes. Run 2026-11-12 on an Intel Mac, one LP-MSPM0G3519 (probe MG000001), Zephyr `main` at `f8da8ea37` plus two open pull requests, Zephyr SDK 0.17.4 GCC 12.2. Port folder with the table, overlays and patches: [portability/zephyr-drivers/](../../portability/zephyr-drivers/README.md).

## 1. Question

Can a Zephyr sample written for another vendor's board run on a TI MSPM0 or MSPM33 LaunchPad with only a devicetree overlay, for ADC, PWM, I2C reads, DMA and flash storage?

## 2. Vendor position

Zephyr's board page for the LP-MSPM0G3519 lists UART, GPIO, CAN, counter, DAC, SPI, VREF, TRNG and watchdog as supported (`boards/ti/lp_mspm0g3519/lp_mspm0g3519.yaml`, read 2026-11-12). It lists no ADC, PWM, I2C, DMA or flash. The `lp_mspm33c321a` board file in the same tree has flash, RAM, clocks and a CRC node and nothing else.

## 3. What was tried

Upstream main already holds drivers for MSPM0 ADC12 (`adc_mspm0_adc12.c`), PWM (`pwm_mspm0.c`), DMA (`dma_ti_mspm0.c`), SPI, GPIO, UART and counter. It holds no MSPM0 I2C or flash driver and no MSPM33 driver beyond clocks. Two open pull requests fill those holes and were cherry-picked onto main, with one hand-resolved devicetree conflict set: the I2C driver (#117311, head `87cf66cb0`) and the flash driver with storage partitions (#91500, head `f1972733f`). Each sample is the unmodified file in Zephyr; this repo adds an overlay per sample (`portability/zephyr-drivers/overlays/`). Builds ran on the Seagate drive, flashing used DSLite after an nRST pulse, the console was read at 115200 baud, and the board was backed up first (main flash read twice, identical).

## 4. How far it got

| Sample | Result |
|---|---|
| `samples/drivers/adc/adc_dt` | Ran. ADC0 channel 2 (PA25) returned 12-bit counts once a second (347, 800, 935, 1082 with the pin unwired). The millivolt field prints 0 because the overlay gives no `vref`. Accuracy not checked: the pin was floating |
| `samples/basic/fade_led` | Ran. Pulse width stepped 0 to 100 percent on the PWM driver with no error; the red LED was not watched and the pin was not measured |
| `samples/subsys/kvss/nvs` | Ran. The reboot counter in flash read 0, 1, 2, 3, 4, 5 over five resets; the address, key and long array read back |
| `samples/subsys/settings` | Ran with the NVS backend. Every save returned OK, values reloaded on the next iteration and `<alpha/beta/source>` was fetched back |
| `samples/sensor/thermometer` (HDC2080) | Builds. With no BoosterPack it prints "Device hdc2080@40 is not ready" and does not hang. A run needs the Sensors BoosterPack |
| `tests/drivers/dma/loop_transfer` | Builds. Fails on the first transfer: "this platform do not support the dma channel", then "unfinished transfer" |
| LP-MSPM33C321A | Not run. See the line |

## 5. The line

- **MSPM0 PWM period.** The driver counts a 16-bit timer from the 80 MHz bus clock, so the longest period is 819 us. `fade_led` as the upstream overlay style gives it (20 ms) fails with `period cycles exceeds 16-bit timer limit` (-134). Setting `ti,clk-prescaler` on TIMA1 did not change that; the overlay uses a 500 us period (2 kHz). A 50 Hz servo needs a different timer or driver change.
- **Flash partitions.** Pull request #91500 puts the code partition at 0x8000 for MCUboot. An image linked there does not boot without a bootloader, so the overlay deletes `zephyr,code-partition`. The storage partition is the last 32 kB (0x78000).
- **Settings backend.** `samples/subsys/settings` selects no backend on this board (`SETTINGS_NONE`) and every save returns -2. `CONFIG_FLASH`, `CONFIG_FLASH_MAP` and `CONFIG_NVS` select NVS. This belongs in the board defconfig.
- **I2C pull request.** It conflicts with current main in the devicetree include lists and node blocks (resolved by keeping both sides) and builds clean after that.
- **DMA.** The channel check fails in the test, not in a data transfer. Cause not found; one run.
- **MSPM33.** Main has no UART, GPIO, ADC, I2C, flash or PWM node for the chip. The UART, GPIO and I2C pull requests apply (the `zephyr-tree.sh` of `ports/micropython/zephyr-mspm33c321a/`), the PWM and counter pull request #119487 conflicts with them in `mspm33c.dtsi` (three-way, timer and sysctl blocks) and was not merged by hand. The HSADC has no driver anywhere; the flash controller has no driver; I2C reads hung in the earlier MicroPython run and were not retraced.

## 6. Next moves

- Fit the Sensors BoosterPack on the G3519 and run the `thermometer` image (`out` build in the port README); read HDC2080 temperature against a reference.
- Wire PA25 to 3V3 and to ground for an ADC accuracy row; add `vref = <&vref0>` to see millivolts.
- Watch the red LED or put a scope on PB26 for the PWM row.
- MSPM33: rebase #119487 onto the I2C stack, then write an HSADC driver (the largest piece), then the flash controller driver.

## 7. Limits

One board, one run per sample. The I2C pull request and the flash pull request are other people's open work, moved by hand onto main; both may change before they merge. The ADC and PWM outputs were not measured on a pin. Nothing was run on the LP-MSPM33C321A. No upstream pull request was opened: TI's contribution policy has to be checked first.
