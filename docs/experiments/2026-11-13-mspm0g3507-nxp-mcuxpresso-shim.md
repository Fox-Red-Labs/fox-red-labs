<!-- experiment
id: E346
board: LP-MSPM0G3507
date: 2026-11-13
status: in progress
reached: verified
line: A 187-line header and a 252-line C file answer NXP's GPIO, LPUART, LPSPI and LPI2C driver calls on the LP-MSPM0G3507; six of NXP's own SDK examples (922 lines) build with 0 lines changed and all six pass their run check, three of them only as far as the hardware on the bench allows (SPI through the chip's internal loopback, I2C with every address NACKed, a button never pressed).
stop: none
-->
# Can NXP MCUXpresso SDK code run on an MSPM0 with a thin shim and a lookup table?

**Short answer.** Yes for GPIO, UART, SPI and I2C controller calls, with named exceptions. NXP's own `gpio_led_output`, `gpio_input_interrupt`, `lpuart_polling`, `lpuart_interrupt`, `lpspi_loopback` and `lpi2c_read_accel_value_transfer` examples, copied byte for byte from `mcuxsdk-examples` at `7f27ca7`, build for the LP-MSPM0G3507 and pass their run check on the board. The change is the layer NXP also writes per board: a `board.h`, three stub headers and six `app.h` files, 56 lines in all.

Terms: [vocab](../vocab.md). The table and the gotchas are on [the porting page](../porting/nxp-mcuxpresso.md). 1 kB = 1,024 bytes.

**Question.** Can code written for NXP's `fsl_*` drivers move to a TI MSPM0 by a header, one C file and a table, with the vendor's own example source untouched?

**Vendor position.** TI's migration skill (`ti-ccstudio-migrate-to-ti`) lists NXP as a source family and works by rewriting the source. NXP ships no MSPM0 support, and its SDK repository `mcux-sdk` was archived on 2025-10-31 (the drivers and examples live on in `mcuxsdk-core` and `mcuxsdk-examples`). No vendor document that turned up says an NXP driver call can be answered by DriverLib.

**What was expected.** Written before the first build: GPIO, LPUART blocking and interrupt calls map one to one; LPSPI and LPI2C map with a rewrite of the config structs; the examples fail where they lean on NXP-only board pieces (`BOARD_InitHardware`, `app.h`), and a board layer fixes that without editing them; eDMA, ADC, timers and flash are table-only.

**What was tried.** MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507 (probe MG350001), backed up with `frl backup` before the first flash. Every API name was looked up in NXP's public driver headers first (147 call names in 30 patterns in `data/porting/apis/mcuxpresso.json`; the verifier found six names that were wrong or not NXP's and they were removed). The shim is `portability/shim/mcuxpresso_on_mspm0/` on a shared core (`mspm0_core/`) that the Renesas shim also uses. The six examples were built with `build.sh` and run with `hw_all.sh` (flash, reset, read the backchannel, match each example's own text):

| Example | Result |
|---|---|
| `gpio_led_output` | banner prints; PA0 driven and toggling (6 changes in 16 debugger samples, pad follows) |
| `gpio_input_interrupt` | banner and the S2 prompt; the button was not pressed |
| `lpuart_polling` | banner and `hello` echoed |
| `lpuart_interrupt` | banner and `abc123` echoed through the example's own UART0 handler |
| `lpspi_loopback` | pass through the chip's internal loopback, 128 of 128 bytes |
| `lpi2c_read_accel_value_transfer` | no sensor: every address NACKs, the example reports it and ends |

**How far it got.** Verified for the UART, GPIO output and SPI loopback examples (they check their own result); run, not verified, for the button and I2C examples.

**The line.** Three things the run showed that reading the headers would not have: (1) OpenOCD's own program-and-verify step reported FRL-E032 on four of the six images although a read-back of the flash matched the image, so the runner accepts a read-back match and resets the core itself; (2) the host keeps console bytes while the port is closed, so a capture opened after the flash starts with the old image's banner; (3) the 512-byte stack the SysConfig linker file reserves is too small for `vsnprintf` behind `PRINTF`, so the build raises it to 2 kB. `tools/check/blink.py` reported "no LED pin toggled" for the LED example because it reads the output-enable register once, at the reset OpenOCD makes when it attaches; a direct read of DOE, DOUT and DIN shows the pad driven (`logs/pin_readback.log`).

**Ideas we did not try.** The ADC, timers, eDMA, watchdog and flash drivers; the LPUART handle API (it is built and not run: no NXP example here calls `LPUART_TransferSendNonBlocking`); the slave side of LPSPI and LPI2C; a Kinetis or LPC (not LPC55) example, whose `fsl_gpio` and `fsl_uart` differ from the MCX-era names used here.

**Next moves.** One jumper from PB8 to PB7 turns the SPI proof from the chip's internal loopback into the pads; then `lpi2c_polling_transfer`, which needs a slave and the LPI2C slave calls; then the ADC and timer rows with a shim each.

**Limits.** One board, six examples, all with an MCX- or i.MX-era `fsl_*` surface. The calls were checked against NXP's headers and the examples' own text, not against an NXP board: no NXP part was run. Interrupt and DMA forms of SPI and I2C are not covered.

**Ask.** One jumper, J2 pin 15 (PB8) to J2 pin 14 (PB7), on the LP-MSPM0G3507.

**Effort.** About 1.5 hours of agent time for this shim and its examples; the shared core, the tables and the Renesas side took the rest of the session. Probe contention from another session added waits.

**Verdict.** Good for the call set the six examples use. The table is the useful part: each row names the NXP call, what it becomes and what differs.
