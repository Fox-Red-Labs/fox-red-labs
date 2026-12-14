# CubeMX project to TI pins: `ioc2ti.py`

Short answer: give it an STM32CubeMX `.ioc` file and a LaunchPad name, and it writes a SysConfig script, a pin-map header and a report that names each TI pin by its printed header label. Of the 353 corpus projects that have pins, 262 (74 percent) map fully on the LP-MSPM0G3507, and all 114 scripts tried in SysConfig passed (on an earlier, wider set, see Numbers). Nothing was run on a board. The corpus is the 602 `.ioc` files of ST's STM32CubeG0 repository at one pinned commit (see Numbers).

Terms: [vocab](../../../../docs/vocab.md). Checked 2026-12-08 with SysConfig 1.27.0, MSPM0 SDK 2.11.00.07 and MSPM33 SDK 1.04.00.00. Expectations written first: EXPECTATION-2026-12-08.txt and, for the corpus run, EXPECTATION-corpus-2026-12-11.txt.

## Use it

```
python3 ioc2ti.py MyProject.ioc --board mspm0g3507 --out out/
```

Boards: `mspm0g3507`, `mspm0g3519`, `mspm0g5187`, `mspm0l1306`, `mspm0l2228`, `mspm0c1104`, `mspm33c321a`. Output:

- `<name>.syscfg`: GPIO (output, input, interrupt, pulls), UART, I2C, SPI, ADC, timer PWM, clock summary.
- `st_pinmap.h`: ST pin to TI pin table, ST peripheral to TI instance names, CubeMX label macros. For the LP-MSPM0G3507, LP-MSPM0G3519, LP-MSPM0L2228 and LP-MSPM0G5187 it also holds the routes: each ST UART, I2C and SPI instance becomes its own chip block, with its pins, interrupt and DMA triggers in a table the layer reads (on the LP-MSPM0G5187 a block is one UNICOMM block in the mode the instance needs, ../PERIPHERALS-mspm0g5187.md); on the first three each ST timer of the project becomes its own chip timer (compare channels, pins, interrupt), and each ST ADC channel gets its chip ADC input and pin (../port/TIMERS-ADC-ROUTES.md).
- `<name>.report.md`: each ST pin and function, its TI pin with the header label ("J4 pin 34 (PA10)"), and every item not mapped with the reason and the nearest alternative. `<name>.map.json` is the same for scripts.

Build with `sysconfig_cli.sh --compiler ticlang --product <sdk>/.metadata/product.json -o gen <name>.syscfg`. To let the layer use the table, build with `-DFR_ST_PINMAP -I<out>`: `HAL_GPIO_Init`, `WritePin`, `ReadPin` and `TogglePin` then move an ST pin to the TI pin in the report. Without the flag the hooks compile to nothing. With routes in the file, `HAL_UART_Init`, `HAL_I2C_Init` and `HAL_SPI_Init` use the routed block and pins, and an ST name with no route returns `HAL_ERROR`. Ran on the LP-MSPM0G3519 through `frl port`: a project with two UARTs and two I2C buses printed on its console UART in 3 of 3 runs ([../port/README.md](../port/README.md)). SPI routes build only.

## How it chooses

- `afdb/<board>.json` comes from TI's SysConfig device data (`gen_afdb.py`), not by hand. A new board is one `boards/<id>.spec.json` and one run of the script.
- A search gives each ST peripheral a TI instance so all pins fit together. Header pins cost least. SWD, reset and forbidden pins (MSPM33 PA21) are never used.
- One UART takes the probe's serial pins, so ST's `printf` shows on the Mac: the one the caller names (`convert(..., vcp="USART1")`; `frl port` reads it from the program's code), else one labelled as the virtual COM port, else USART2 on PA2, else the first. That UART is placed first, so the search budget cannot run out before it gets those pins. LEDs and buttons land on board LEDs and buttons.
- Crystal and debug pins are handled without a pin.
- A GPIO goes only to a port the layer's GPIO calls reach: A and B, and C on the LP-MSPM33C321A. The LP-MSPM0G3519 has a port C that those calls do not drive; UART, I2C and SPI pins may still land there, because a route sets the pin function itself.
- `convert(..., force={"PB9": "PA10"})` (`frl port --pin PB9=PA10`) places a GPIO where the caller says and keeps every other choice off that pin.

## Numbers

**The corpus** is every `.ioc` file in `github.com/STMicroelectronics/STM32CubeG0` at commit `51075a5d4cb5147e46e3747ecaa3b699377c330f` (committed 2026-10-09; the head of the clone kept for the fit and corpus runs, with 602 `.ioc` files): 602 files. Ask `git clone` for that commit and run:

```
python3 run_corpus.py --corpus <STM32CubeG0 clone> --boards mspm0g3507,mspm0g3519,mspm0l2228,mspm0g5187,mspm0l1306,mspm0c1104 --out logs/<date>/corpus-g0
```

249 files have no pin to map ("trivial"), so percentages are of the other 353. 0 converter errors. Run on 2026-12-11 (about 10 minutes for six boards). Logs: [logs/2026-12-11/corpus-g0/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/cubemx/logs/2026-12-11/corpus-g0), a `summary.md` and `summary.json` per board. The MSPM33C321A was not run on this corpus. The pin-fit ranking over the same 602 files is in ../port/FIT-AND-REPORT.md.

| Board | Full | Partial | None |
|---|---|---|---|
| G3507, G3519, G5187, L2228 | 262 (74%) | 29 (8%) | 62 (18%) |
| L1306 | 243 (69%) | 36 (10%) | 74 (21%) |
| C1104 | 249 (71%) | 42 (12%) | 62 (18%) |

Reasons on the G3507 (pins, files): comparator 25 (13), LPTIM 21 (7), USB-PD 16 (2), clock-out 14 (5), CEC 14 (7), RTC 9 (4), CAN 8 (4), UART clock pin 4 (2), I2C SMBus alert 2 (1). The L1306 and C1104 add "no fit" (L1306: 68 pins, 5 files; C1104: 26 pins, 4 files).

**The earlier run (2026-12-08, not re-run).** A wider, unpinned set of 837 `.ioc` files (687 distinct): STM32CubeG0, CubeF4, CubeWB, CubeWBA and 22 libraries. It gave 416 full, 51 partial, 76 none and 294 without pins on the G3507; 385 full on the C1104 and 391 on the L1306; 398 on the MSPM33C321A. Logs: [logs/2026-12-08/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/cubemx/logs/2026-12-08). It included the STM32CubeG0 files (commit not recorded); the other files of it are not in the pinned corpus. The 114 SysConfig checks ran on samples of it: 30 of 30 on the G3507, 14 of 14 on each of the other boards. First SysConfig runs were worse: 8 of 12 on the G3507 and 0 of 14 on the L1306, C1104 and MSPM33 (a property the chip lacks, pin names with an analog suffix, HSADC settings). Fixed, then 114 of 114. A pass means SysConfig accepts the script, not that a program built or ran. The expectation of that run guessed 55 to 75 percent full of all 837 files; it gave 50 percent.

## Limits

DMA, interrupt priorities and clock detail are not translated: the script keeps SysConfig's default clock (MCLK 32 MHz) and computes baud and timer values for it. Input capture and output compare reserve the pin only. On the LP-MSPM0G5187 the table moves GPIO pins, UART, I2C and SPI; its timer and ADC choices stay the layer's own. On the LP-MSPM33C321A, LP-MSPM0L1306 and LP-MSPM0C1104 the layer's UART, I2C, SPI, timer and ADC choices stay its own and the table moves GPIO pins. Timer routes keep the chip timers the layer owns out of the choice for a timer with no pin (TIMG8 is ST's LPTIM1 on the LP-MSPM0G3507 and LP-MSPM0G3519; TIMG12 and TIMG5 are the RTC wake-up and low-power timers on the LP-MSPM0L2228); a timer that has pins can still land on one of them, and then that LPTIM1 or wake-up is not available. The search keeps the best twelve candidates of every chip timer for a timer group on the routed boards (it kept the best sixty of all timers, which a busy TIMA0 could fill); the result was the same on the three routed boards for the 602-file corpus (checked on 2026-12-09, before the 2026-12-11 run above, which was not compared file by file with it). Trap list: ALTERNATE-FUNCTIONS.md. Tests: `tools/tests/test_cubemx_ioc2ti.py`.
