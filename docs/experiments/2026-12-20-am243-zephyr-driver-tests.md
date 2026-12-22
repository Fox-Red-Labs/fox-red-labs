<!-- experiment
id: E373
board: LP-AM243
date: 2026-12-20
status: works
reached: run
line: On Zephyr main 0b2eef3fa, five of twelve upstream suites pass 3 of 3 on the LP-AM243's R5F from RAM; five more build and run but fail for a reason named below; CAN and DMA have no node or driver.
stop: none
page: none
-->
# Upstream Zephyr driver tests on the LP-AM243 R5F core, run from RAM

Terms: [vocab](../vocab.md) (Zephyr, devicetree, overlay, R5F). Overlay: a small file that adds board pins or devices to the hardware description. TISCI: the message interface a core uses to ask the chip's system firmware for power and clock. 1 kB = 1,024 bytes.

Five of twelve upstream Zephyr suites pass 3 of 3 on the LP-AM243's R5F core, run from RAM: kernel timer, kernel threads, spi_loopback (internal loopback), a one-pin GPIO suite and pwm_api. Five more build and run but fail, each for a reason named in the table. CAN and DMA have no devicetree node, binding or driver.

**Question.** Which upstream Zephyr driver tests build and pass on the LP-AM243's R5F core, and which need a driver rather than a board overlay? This answers the build-only count on [the 2026-11-13 page](2026-11-13-lp-am243-upstream-zephyr-driver-tests.md).

**What we tried.** Zephyr main 0b2eef3fa, eleven driver and kernel suites plus a one-pin GPIO suite, built for lp_am243 r5f0_0 with board overlays for gpio, i2c, pwm and adc, each loaded from RAM (a small loader stub with `AM243X_BARE=1` sets the MPU (memory protection unit) and caches) and run 3 times. Tested with: Zephyr SDK GCC 14.3.0 cross toolchain, CMSIS v5 module, CCStudio 21.0.1 scripting, XDS110 probe, SW4 as shipped, nothing written to flash, Mac host. Logs: `am243x/bench/zephyr-upstream-tests/2026-12-20/`, rows `upstream-test-*` in `data/results/am243x.csv`.

**Expectation (written before the first run).** The five suites that built on 2026-11-13 (uart, counter, spi_loopback, kernel timer, kernel threads) build again on current main. Uart, counter, timer and threads pass 3 of 3; spi_loopback needs a MISO-to-MOSI wire and fails without one. With board overlays, gpio (single-pin test), i2c and pwm build; ADC builds but fails, because the compatible match to the AM64x ADC block is unproven. CAN and DMA stay missing: no devicetree node and no driver. Anything that fails to boot is the stub's MPU setup, not the test.

Smoke check before the first test: the 2026-11-06 hello image prints from RAM on this bench, so the SoC is powered.

| Suite | Built | Ran | Passed of 3 | What happened |
|---|---|---|---|---|
| kernel timer_api | yes | 3 | 3 | pass |
| kernel thread_apis | yes | 3 | 3 | pass |
| spi_loopback | yes | 3 | 3 | pass; upstream now has a lp_am243 overlay using the McSPI (the chip's SPI controller) internal loopback, so no wire |
| gpio_api_1pin (overlay) | yes | 3 | 3 | pass on the red LED pad, no wire |
| pwm_api (overlay) | yes | 3 | 3 | pass after naming one pad; before that, `PWM device is not ready` |
| uart_basic_api | yes | 3 | 0 | 6 of 7 cases; `test_poll_out_blocking: (elapsed_us >= min_us is false)`: `uart_poll_out` returns in 1 us, the test wants 60 |
| counter_basic_api | yes | 3 | 0 | no counter device exists; every case fails the first assert |
| gpio_basic_api (overlay) | yes | 3 | 0 | 3 of 4 suites pass; the port suite needs two pins |
| i2c_api (overlay) | yes | 3 | 0 | controller works; `Fail to write to sensor GY271`, no such sensor on the board |
| adc_api (overlay) | yes | 3 | 0 | `Synchronous External Abort @ 0x28001040` at the first ADC register write; see below |
| can/api | no | 0 | 0 | no MCAN (the chip's CAN FD controller) node, binding or TI driver |
| dma/loop_transfer | no | 0 | 0 | no UDMA (the chip's DMA engine) node, binding or driver |

**Against the expectation.** Right: timer and threads pass, spi needed no wire after all, CAN and DMA stay missing, ADC fails. Wrong: uart did not pass (one upstream timing case fails on this driver); counter "built" on 2026-11-13 only because the test is empty on this board, so that page's 5 of 11 was 4 of 11 meaningful builds; i2c failed for want of a sensor, not a driver; the ADC failure is not an overlay problem. The boot stub was not the cause of any failure.

**ADC variants.** v1 (no pinctrl): the suite runs and fails 7 cases with `ADC device is not ready`. v2 (pinctrl only) and v3 (TISCI power domain added): `***** DATA ABORT *****`, `Synchronous External Abort @ 0x28001040` in 3 of 3 runs each. v4 (a TISCI get_device call added): no abort; `test_adc_asynchronous_call` passes, the next two cases fail with samples reading `0x8000` (the test's invalid value), and the log ends mid-suite (reason not recorded). v5 (power-management init): the three logs are empty. Suspected cause: the driver does not request the block's power or clock; v4 shows the abort goes away with a get_device call but the samples are still invalid. Not confirmed.

**Missing upstream, from reading the tree.** CAN: `am64x_main_power_domains.dtsi` has `mcan0_pd` and `mcan1_pd`; there is no MCAN node in `am64x_main.dtsi`, no TI binding in `dts/bindings/can`, and no TI wrapper in `drivers/can` (the generic `can_mcan` core has wrappers for Microchip, NXP LPC, STM32H7, SAM, Infineon and MSPM0). DMA: BCDMA and PKTDMA (the two halves of the UDMA engine, block copy and packet) appear only as power domains; no node, binding or driver (the "udma" file in `drivers/dma` is for another vendor's chips). No drivers were written here.

**Thread switch.** Zephyr's `latency_measure` on the same core: k_yield 0.496 to 0.520 us, blocking semaphore take 0.616 us, give 0.639 us (3 runs; its timer tick is 41 ns, so each is a few ticks). TI's FreeRTOS example on this board read 2.439 us (semaphore, 2,000,000 switches, a different method). The two methods differ, so the 3.8 to 4.9 times gap (2.439 against 0.639 and 0.496) is indicative.

**Limits.** Overlay pad choices (LED pad as loopback, GPMC0_AD3 for EPWM0 A, a restated UART0 pad for ADC pinctrl) were chosen from the datasheet pin table without a schematic. I2C EEPROM presence on the LaunchPad was not checked. Nothing was wired.

**Rerun it.** Build one suite with `am243x/zephyr-tests/build.sh <test path> <name>` (all eleven: `buildall.sh`), run it three times under the probe lock with `python3 am243x/zephyr-tests/run.py <logdir> <name>`; a pass prints `<name> run1 PASS` and `SUMMARY ... passed 3/3` (full commands: `am243x/zephyr-tests/README.md`). Problems and fixes: [`am243x/FAQ.md`](../../am243x/FAQ.md).

**The line.** Single-pin GPIO, SPI (internal loopback), PWM, timers and threads pass on this core; ADC, MCAN and DMA need driver work, not overlays. Next: request power and clock in the ADC driver (the v4 get_device result is the lead), add an MCAN node and TI wrapper, add a UDMA driver.
