<!-- experiment
id: E320
board: LP-EM-CC2755P10
date: 2026-11-10
status: works
reached: run
line: Every DIO of the LP-EM-CC2755P10 (23 pins) and LP-EM-CC2340R5 (26 pins) is now a valid ESPHome pin on the cc27xx and cc23xx platforms, with a table of header pin, board use and signals made from TI's board and device data. On the CC2755P10, a self test of 19 DIOs (console output read, not saved) had 17 read 1 with a pull-up, 0 with a pull-down and follow an output, and DIO16 and DIO19 differ; SWD and the 32 kHz crystal pads are refused.
stop: none
-->
# Can every DIO of the TI LaunchPad kits be an ESPHome pin, with the pins the board already uses marked?

**Short answer.** Yes. The first platforms mapped two LED pins and ignored the rest. The TI GPIO driver on these chips indexes its pin table by DIO number, so the platform's pin number is the driver index and every DIO works with no extra SysConfig entry. A table (`components/cc27xx/pindata.json`, printed in the README) lists each DIO, its BoosterPack header pin, what the LaunchPad already uses it for and which peripheral signals the chip can route to it; ESPHome's pin validation uses it, so a pin that does not exist or is the debug port gets an error naming the board. A self test on the LP-EM-CC2755P10 set 19 DIOs to input with pull-up, input with pull-down, and output high and low, and read each back: 17 gave 1, 0, 1, 0 as expected; DIO16 (the red LED) read 0 with the pull-up, and DIO19 (the SPI flash's chip select) read 1 with the pull-down. Both are probably the board's own parts loading the pin, which this test did not isolate. The console output of the test was read live and not saved.

Terms: [vocab](../vocab.md). Shim: the thin layer of code that makes TI's driver calls look like what ESPHome expects. Pindata: `pindata.json`, the table of DIOs. SysConfig: TI's tool that generates a chip's pin and driver setup. Driver index: the position of a pin in the GPIO driver's table. Board facts: [CC2755P10](../../cc2755p10/README.md), [CC2340R5](../../cc2340r5/README.md).

**Question.** Which DIOs can an ESPHome YAML name on each board, and which are the board's own?

**Worked example.** An external LED on the CC2755P10 goes on a pin the board does not use. DIO15 is free in the table: wire the LED's resistor to "BoosterPack header pin 35 (DIO15)", its other end to ground, and write `pin: DIO15` (or `15`) in the YAML. The pin data gives the header pin number but not the connector's J label, so the J number is not stated here; read it from the board's silkscreen.

**What was expected.** The user guides name the header pins; TI's SDK carries the same data in `source/ti/boards/.meta/<board>.syscfg.json`, and SysConfig's device files list which signals each pin can carry. Combining them gives the table. The CC2340R5 board file is for the 40-pin RKP package, not the 32-pin RHB package in the SDK's default device name.

**What was tried.**

1. `gen_pins.py` reads the two TI files and writes the JSON. First run used the wrong package for the CC2340R5 (RHB), which put the LEDs on DIO17 and DIO18; the quick start guide (SWRU588A) has them on DIO14 and DIO15, buttons on DIO10 and DIO9, flash select on DIO6, UART on DIO20 and DIO22, I2C on DIO0 and DIO24. The RKP package matches all of those.
2. Pin validation in the platform; GPIO mapping in the shim for any DIO between the driver's lower and upper bound.
3. Self test on the CC2755P10 (in a YAML `interval` lambda, 19 pins).

**Error texts.** Writing a pin that is not a number gives `Invalid pin: <value> (write the DIO number, for example DIO16)` ([FAQ](../../cc2755p10/FAQ.md#how-do-you-write-a-pin-in-an-esphome-yaml-for-the-lp-em-cc2755p10)). A pin the chip lacks gives `DIO<n> does not exist on <board>; the chip has DIO0, DIO1, ...` ([FAQ](../../cc2755p10/FAQ.md#esphome-says-dion-does-not-exist-on-the-board-what-does-the-board-name-mean)). SWD and 32 kHz pads give `DIO<n> is the SWD (debug) on <board> and cannot be used as a GPIO here` or `... is the 32 kHz crystal pad on <board> ...` ([FAQ](../../cc2755p10/FAQ.md#esphome-says-a-dio-cannot-be-used-as-a-gpio-here-why)). The default `binary_sensor: gpio` stopped with `KeyError: 'use_interrupt'` ([FAQ](../../cc2755p10/FAQ.md#esphome-stops-with-keyerror-use_interrupt-on-a-binary_sensor-what-is-missing)). Why DIO16 reads 0 and DIO19 reads 1: [DIO16](../../cc2755p10/FAQ.md#why-does-dio16-read-0-with-a-pull-up-on-the-lp-em-cc2755p10), [DIO19](../../cc2755p10/FAQ.md#why-does-dio19-read-1-on-the-lp-em-cc2755p10-with-a-pull-down).

**How far it got.** Run on the CC2755P10, result not saved; the CC2340R5 uses the same code, checked against the guide's table and not self-tested pin by pin.

| Check | Result | Cause tag | What fixed it |
|---|---|---|---|
| Table for the CC2340R5 with the SDK's default package | LEDs on DIO17, DIO18 | Our mistake | Use the RKP package the LaunchPad carries |
| `binary_sensor: gpio` default | `KeyError: 'use_interrupt'` | Third-party behavior | Per-platform defaults have no entry for the TI names; the platform uses nrf52's, with interrupts off |
| Self test, 19 DIOs | 17 of 19 gave pull-up 1, pull-down 0, out high 1, out low 0; DIO16 pull-up 0; DIO19 pull-down 1. Output read on the console, not saved (no results row, no log) | Unknown (suspected: Setup or handling) | The board's LED on DIO16 and flash on DIO19 are the likely loads; not isolated by removing them |

**What this does not establish.** The read-back tests the driver and the input buffer, not a connected circuit. GPIO interrupts are not wired up, so a button is polled (16 ms loop). The SPI-flash pins share the BoosterPack SPI bus. No pin was checked against a scope.

**Ask.** None.

**Effort.** 50 minutes.

**Verdict.** Good. The pin table is the useful part; the GPIO code was already almost right.
