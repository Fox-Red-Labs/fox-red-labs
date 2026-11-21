<!-- experiment
id: E347
board: LP-MSPM0G3507
date: 2026-11-13
status: in progress
reached: verified
line: A 211-line header and a 256-line C file answer Renesas FSP's IOPORT, SCI UART, SCI SPI, SPI, IIC master and GPT calls on the LP-MSPM0G3507; three of Renesas's own RA example projects (1,433 lines) build with 0 lines changed, sci_uart answers a bad number through the write and callback path, and sci_spi and iic_master run to their own sensor checks; running sci_uart found a UART transmit bug in the shim, now fixed.
stop: none
-->
# Can Renesas FSP code run on an MSPM0 with a thin shim and a lookup table?

**Short answer.** Yes for the common driver calls, with named exceptions. Three example projects for the EK-RA2E1 from `ra-fsp-examples` at `c74f31f` (`sci_uart`, `sci_spi`, `iic_master`) build for the LP-MSPM0G3507 with no change to their source. `sci_uart` answers input through the interrupt, write and callback path; the other two run to the point where they need a sensor. The shim needed one real fix, found by the first run.

Terms: [vocab](../vocab.md). The table and the gotchas are on [the porting page](../porting/renesas-fsp.md). 1 kB = 1,024 bytes.

**Question.** Can code written for Renesas's FSP drivers move to a TI MSPM0 by a header, one C file and a table, with the vendor's own example source untouched?

**Vendor position.** TI's migration skill lists Renesas as a source family and works by rewriting the source. Renesas ships no MSPM0 support, and FSP's drivers take their settings from files the FSP Configurator writes (`hal_data.c`, `main.c`), so an example is not a complete program without them. No vendor document that turned up says an FSP call can be answered by DriverLib.

**What was expected.** Written before the first build: `R_IOPORT_*`, `R_SCI_UART_*`, `R_SPI_*` and `R_IIC_MASTER_*` map with a rewrite of the instance structs; the Configurator's files are the main work and a board layer writes them; RTT printing needs a stand-in; callbacks are the place the models differ (RA calls back from an interrupt after the call returned).

**What was tried.** Same toolchain, board and probe as the NXP run. Every API name was looked up in `renesas/fsp` headers first (109 call names in 25 patterns, `data/porting/apis/renesas-fsp.json`). The shim is `portability/shim/fsp_on_mspm0/` on the shared core; each example gets a hand-written `hal_data.h` and `hal_data.c` (what the Configurator writes), a stand-in for SEGGER's `SEGGER_RTT.h`, and a `main` that calls `R_BSP_WarmStart` at the two points RA's start-up code does.

| Example | Result |
|---|---|
| `sci_uart` | UART0 opens at 115200; `500` answered with "Invalid input. Input range is from 1 - 100"; `50` accepted, `R_GPT_*` return success, the PWM pad was not measured |
| `sci_spi` | the pin table applies, the write and read complete with callbacks, and the example's own sensor check fails with error 0x1b (no sensor, a read sends zeros) |
| `iic_master` | the bus opens, the first write ends in `I2C_MASTER_EVENT_ABORTED`, the example reports "I2C write failed" and error 0x12c |

**How far it got.** Verified for `sci_uart` (the example checks its own result); run to the sensor check for `sci_spi` and `iic_master`.

**The line.** The first `sci_uart` run replied nothing: `R_SCI_UART_Write` returned success and no byte left, because MSPM0's transmit interrupt fires when the FIFO drains to its level and never for a FIFO that is already empty. The shim now fills the FIFO first (the same fix is in the NXP `LPUART_TransferSendNonBlocking`). It took more than three tries and the debugger to find: the receive interrupt, the callback and the baud divider were all fine (a breakpoint in the callback hit with the right event), the write call was reached with the right length, and then no transmit interrupt followed. Other findings: the Configurator's baud and bit-rate settings are divider registers, so a generated `hal_data.c` needs two initializers replaced; the SPI and IIC callbacks run before the call returns; a read sends zeros.

**Ideas we did not try.** ADC, DTC and DMAC transfers, the watchdogs, flash, the external-IRQ driver and the AGT timer; RA examples with an RTOS (FreeRTOS projects); SPI slave mode and 10-bit I2C; a sensor on the bus to prove the data paths.

**Next moves.** One jumper from PB8 to PB7 and a sensor on I2C turn the two sensor examples into real runs; a scope or a second pin on PA27 measures the PWM duty; then the ADC and DTC rows.

**Limits.** One board, three examples, all for the EK-RA2E1's small driver set. No RA part was run, so no RA behavior was compared. The shim is not FSP: callbacks, clocks, power modes and error codes beyond what the examples use are not reproduced.

**Ask.** One jumper, J2 pin 15 (PB8) to J2 pin 14 (PB7), on the LP-MSPM0G3507; the I2C example also needs a sensor.

**Effort.** About 1.5 hours of agent time for this shim, most of it the UART bug.

**Verdict.** Good for the call set the three examples use. The UART bug is the point of using a vendor's own example: a self-test written by the shim's author would have used the shim's own call order.
