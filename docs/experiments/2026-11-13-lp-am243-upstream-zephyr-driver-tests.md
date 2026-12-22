<!-- experiment
id: E342
board: LP-AM243
date: 2026-11-13
status: works
reached: run
line: Upstream Zephyr 4.5 builds 5 of 11 driver and kernel test suites for the LP-AM243 R5F core; four more need only a board overlay and CAN and DMA have no node or driver. The board run came on 2026-12-20 (E373): five suites pass 3 of 3 from RAM.
stop: none
-->
# Which upstream Zephyr tests build for the LP-AM243's R5F core, and where is the driver missing?

**Short answer.** Five of eleven build. Gpio, I2C, PWM and ADC stop on a missing board overlay while the SoC tree has 7, 6, 9 and 1 nodes with drivers. CAN and DMA have no node and no driver in the tree.

Answered on 2026-12-20: see [the run on the board](2026-12-20-am243-zephyr-driver-tests.md).

Terms: [vocab](../vocab.md). 1 kB = 1,024 bytes.

**Question.** For software written against an NXP or Renesas industrial MCU's driver API, which building blocks does upstream Zephyr already give a TI AM243x R5F, and which are a real gap?

**Vendor position.** Upstream has a `lp_am243/am2434/r5f0_0` board with UART, GPIO LEDs and timers; the sample set builds.

**What was tried.** Zephyr 4.5 upstream (8a211ef8b), GCC 14.3.0 cross toolchain, CMSIS v5 module, `am243x/tools/zbuild_upstream.sh <test> <name>`: `uart_basic_api`, `counter_basic_api`, `spi_loopback`, `gpio_basic_api`, `i2c_api`, `pwm_api`, `adc_api`, `can/api`, `dma/loop_transfer`, `kernel/timer`, `kernel/threads`. Then from RAM with `AM243X_BARE=1 am243x/tools/ram_capture.py`.

**How far it got.** Compile.

| Step | Result | Cause tag | What fixed it |
|---|---|---|---|
| Build with cmsis_6 module | `cmsis_core.h` not found | Tool or docs | CMSIS v5 module at the revision in `west.yml` |
| 5 suites | built, 33 to 84 kB of RAM | | |
| gpio, i2c, pwm, adc | stop on `#error` for a missing board overlay | Tool or docs | overlay, not a driver |
| CAN, DMA | no MCAN node, no UDMA node, no driver | Chip limit (in the upstream tree) | a node plus a wrapper over the generic can_mcan core; a UDMA driver |
| Run on the board | DSLite -1170 at CS_DAP_0, twice | Setup or handling | needs its own 3 A USB-C source (FAQ) |

Logs: `am243x/bench/zephyr-upstream-tests/`.

**The line.** The driver gap that blocks an industrial port is CAN and DMA, not GPIO, I2C, SPI or PWM.

**Next moves.** Power the board, run the five from RAM, write overlays for the four, then the MCAN node. Translation names for the NXP side are in `data/porting/apis/mcuxpresso-sdk.json`.

**Limits.** Build only. The ADC compatible match to the AM64x block is unproven.

**Ask.** A 3 A USB-C source on the LP-AM243.

**Effort.** About one hour of agent time.

**Verdict.** Useful map, nothing proven on silicon yet.
