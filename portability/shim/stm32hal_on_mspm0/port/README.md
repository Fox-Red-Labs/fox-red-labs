# Does one command move an STM32CubeMX project to a TI board?

Short answer: for three of three real applications, yes, as far as a bare board can show. A bare-metal sensor logger went from its folder to an LP-MSPM0G5187 with one command and no edit, and printed its own boot line in 3 of 3 runs. A FreeRTOS motor controller with two UARTs and two I2C buses did the same on an LP-MSPM0G3519, once each ST instance had its own TI block. A FreeRTOS and FatFs tracker with three UARTs, two SPI buses and a watchdog did too, once the layer carried its SD-card speed-change line. None had its sensors, motors or card wired: each proof is the program's own text and what it does when its parts are missing. Each run wrote a report.

Words used here. The layer is the code in this shim folder that gives ST's HAL, LL and BSP calls bodies that run on an MSPM0 chip. A call is carried when the layer has a body that does the work, a stand-in when the name compiles and does nothing or returns an error, and missing when the layer has no such name. The kick gate is `kick.sh`, the layer's regression script: it runs a self-test, a busy-system and a robustness stage on a board, and a board with those stages has a kick tier. The gate images are the 13 test images the layer builds for every board; a change that leaves their bytes the same cannot have changed what they do. Each "Expectation" file is a short note of what was predicted, with a probability, written before the run. 1 kB = 1,024 bytes.

Terms: [vocab](../../../../docs/vocab.md). Checked 2026-12-09 with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, and arm-none-eabi-gcc 14.3.1 for the ST-side size. Expectations written first: EXPECTATION-apps-2026-12-09.txt, EXPECTATION-instances-2026-12-09.txt for the instance routes and EXPECTATION-spi-cr1-2026-12-09.txt for the SPI speed change.

## Use it

```
python3 tools/frl/frl.py port <st-project-folder> --to mspm0g5187 --out <folder>
python3 tools/frl/frl.py port <st-project-folder> --to mspm0g5187 --out <folder> --flash --probe <probe serial> --console <port> --runs 3
```

Boards: `mspm0g3507`, `mspm0g3519`, `mspm0g5187`, `mspm0l2228`, `mspm0l1306`, `mspm0c1104`. A project with FreeRTOS builds for `mspm0g3507` and `mspm0g3519` only. Add `--boot-once` for a program that prints only at boot, `--baud` for a console that is not at 115200, and `--pin PB9=PA10` to put one of the project's GPIO pins on a TI pin of your choice (a software UART's TX on the probe's serial input, PA10 on these boards). Nothing in the project folder is edited, and nothing from it is copied into this repository.

What it does, in order, stopping at the first step it cannot do (exit status 2, report still written):

1. **Intake.** Finds the `.ioc`, the project's own C and C++ files and include folders, and its defines from the CubeMX Makefile or the CubeIDE `.cproject`. ST's HAL, CMSIS, FreeRTOS kernel and ST middleware folders are left out; FatFs and other third-party code in the project are built as the project's own.
2. **Pins.** [`cubemx/ioc2ti.py`](../cubemx/README.md) picks TI pins and writes `pins/port.syscfg`, `st_pinmap.h` and its report. The UART the program's own code transmits on goes to the probe's serial pins. On `mspm0g3507`, `mspm0g3519`, `mspm0l2228` and (UART, I2C and SPI only) `mspm0g5187`, `st_pinmap.h` also carries one route per ST UART, I2C and SPI instance (chip block, pins, interrupt, DMA triggers), and the layer follows it.
3. **Check.** Compiles every file alone against the layer and keeps every error. These are the lines a person must change.
4. **Build.** [`build.sh`](../build.sh), or [`build_rtos.sh`](../../st_middleware/freertos/build_rtos.sh) with the project's own CMSIS-RTOS wrapper, links the image against the board's `selftest.syscfg`.
5. **Report.** `PORT-REPORT.md` and `port-report.json`.
6. **Flash**, only with `--flash`: backup, flash, console capture, as many runs as `--runs` says.

## What the report holds

- Every `HAL_`, `LL_` and `BSP_` call the project makes, as carried (the layer has a body that does the work), stand-in (compiles, does nothing or returns an error) or missing, with the first place it is used and whether a board run of the layer ever checked it.
- Each ST pin and the TI pin it was given, then the pins the layer wires itself on that board (ADC and PWM; also UART, I2C and SPI on a board with no routes), and any moved GPIO that lands on one of them.
- On a board with no routes, ST instances that share one TI block (two UARTs, two I2C buses), marked "will not work as written". On a board with routes, any instance the pin step could not place.
- The clock the project asks for and the clock the chip gives, from the layer's own planner run on the host.
- Flash and RAM of the TI image beside an ST build of the same project at the same optimization level.
- Every line that does not compile, with the source line and what the error means.
- With `--flash`, the first console lines of each run.

## What the tool answers since 2026-12-10

Five questions an engineer asks before moving a project, and how far each is proven. Each has its own page.

| Question | What there is | Proven how far |
|---|---|---|
| Which TI part fits? | `frl port <folder> --fit` ranks the boards in the pin database; `--to auto` picks one (FIT-AND-REPORT.md) | Host only. Seven boards, not TI's catalogue |
| How much work is left? | A verdict block and an ordered list at the top of the report, every direct register touch marked carried, does nothing or does not compile, and what each stand-in call costs (FIT-AND-REPORT.md) | Host only, on the three applications |
| Do my timers and ADC move too? | On the LP-MSPM0G3507, LP-MSPM0G3519 and LP-MSPM0L2228, ST timer and ADC channels take their chip timer, pin and ADC input from the CubeMX file (TIMERS-ADC-ROUTES.md) | LP-MSPM0G3507 and LP-MSPM0G3519: 15 of 15 checks in 3 runs each; LP-MSPM0L2228: 14 pass, 1 skip (C15, no fourth compare channel) in 3 runs. PWM seen on the pad at the asked frequency and duty on all three (1,001 Hz for 1,000 asked); on the G3507 and L2228 through a capture channel, because the GPIO data-in stays flat there. Capture shows timing, not voltage |
| Am I on the layer for good? | A four-driver test application moved to DriverLib one driver at a time, and `port/native_plan.py`, which lists the DriverLib calls behind each ST call a project makes (NATIVE.md) | Flash falls from 9.0 kB on the layer to 3.2 kB with no layer. Ran on the LP-MSPM0G3507: 8 of 8 checks at every step in 3 of 3 runs, 18 of 18 runs |
| Does it open in Code Composer Studio? | `port/ccs_export.py` writes a project CCS imports (CCS-EXPORT.md) | Headless import and build in CCS 21.0.1 for the small and medium applications. Debug not tried |
| Does it behave like the ST board? | One source for the NUCLEO-G071RB and the LP-MSPM0G3507 driving an SSD1306 display ([test/side_by_side/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/test/side_by_side)) | Ran with no display on both boards, 3 runs each, 0 source lines changed: boot, `oled=absent` and `3 of 3` equal in all six logs ([RESULTS-2026-12-11.md](../test/side_by_side/RESULTS-2026-12-11.md)). The wired run with the display is not done |

## The three applications

None is an ST example and none is in the coverage corpus. Reports and console logs: [logs/2026-12-09/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/port/logs/2026-12-09).

| | Small | Medium | Large |
|---|---|---|---|
| Project | `orisharabi/stm32-environmental-data-logger` at a42eb113c997 | `GUAIK-ORG/CawFOC` at 0d00ac3060da | `cepa/aegir-gps-tracker` at fce42d10ef84 |
| What it is | STM32F446RE, bare metal, CubeIDE: BME280 on I2C, timer, UART | STM32F407VG, FreeRTOS, CubeMX Makefile: two motors on TIM1 and TIM8, two I2C buses, two UARTs | STM32F401CC, FreeRTOS and FatFs over SPI, CubeIDE: three UARTs, two SPI buses, I2C, watchdog |
| Licence | none stated | MIT | none stated |
| Board | LP-MSPM0G5187 | LP-MSPM0G3519 | LP-MSPM0G3519 |
| Files that compile unchanged | 12 of 12 | 15 of 15 | 28 of 28 |
| Lines to change | 0 | 0 | 0 |
| Calls: carried, stand-in, missing (2026-12-09 reports) | 30, 6, 0 | 37, 9, 0 | 49, 9, 0 |
| Image, host build of 2026-12-11 (round 3; the images flashed on 2026-12-09 have other sizes, in the CSV rows) | 28.3 kB flash, 1.2 kB RAM (ST build: 18.0 and 2.2) | 43.2 kB flash, 19.9 kB RAM (ST build: 51.2 and 21.2) | 75.4 kB flash, 32.3 kB RAM (ST build: 54.3 and 5.4; its FreeRTOS heap is the C library's, `heap_3.c`, which the size tool does not count, so the RAM figures are not like for like) |
| Clock asked, given | 84 MHz, 80 MHz | 168 MHz, 80 MHz | 84 MHz, 80 MHz |
| Pins: mapped, not mapped | 5, 0 (2026-12-09) | 14, 0 (2026-12-10 run, timers routed; 11, 3 on 2026-12-09) | 24, 0 (2026-12-09) |
| On the board | `ERROR,SENSOR_INIT` 5.2 s after the capture opened, 3 of 3 runs (no sensor is wired, so this is the program's own answer) | its boot line `CAW-[DEBUG] <Core/Src/main.c> \| <110> \| <main>: CAW FOC`, 3 of 3 runs; then its tasks retry the encoder on I2C (none is wired) | `main: GPS Tracker v5`, the I2C scan (0 devices) and `[476:sdTask] ... SD card fail` from a FreeRTOS task, 3 of 3 runs, at 9600 baud from the program's own bit-banged UART (`--pin PB9=PA10`); it then restarts every 8.02 s, its own watchdog (8.19 s as set for ST's 32 kHz clock) |

**What the medium one needed.** Three things, all in the tool or the layer, none in the project ([logs/2026-12-09/medium-instances/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/port/logs/2026-12-09/medium-instances)):

- *Its own block per ST instance.* See the [FAQ entry](../../../../mspm0g3519/FAQ.md#a-freertos-st-project-built-for-the-g3519-prints-nothing-and-the-port-report-says-will-not-work-as-written). Without routes `USART1` and `USART2` are one TI UART and one handle slot: the second `HAL_UART_Init` took the slot, the logger's `HAL_UART_Transmit_IT` on the first handle never finished, and the program hung there (the three silent runs in [logs/2026-12-09/medium/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/port/logs/2026-12-09/medium), and one halt). With routes USART1 is UART0 and USART2 is UART1, I2C1 and I2C2 are I2C1 and I2C0, and a halt finds the CPU in a FreeRTOS task.
- *The console UART on the probe's pins.* The CubeMX file says nothing about which UART carries text, and the pin step guessed USART2 (ST's Nucleo habit). The tool now reads it from the program: a printf retarget, then `HAL_UART_Transmit` calls, then a handle passed to the program's own functions.
- *`__FILE__` as the project's build has it.* See the [FAQ entry](../../../../mspm0g3519/FAQ.md#an-st-projects-boot-line-never-appears-although-it-prints-because-it-prints-__file__). The logger prints `__FILE__` into a 128-byte buffer. With the full path of this build the line lost its line end and the capture, which kept whole lines only, showed nothing. The build now maps the project folder away (`Core/Src/main.c`), and `capture.py` keeps a last line with no line end.

**What the large one needed.** Again nothing in the project ([logs/2026-12-09/large-cr1/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/port/logs/2026-12-09/large-cr1)):

- *The SD-card speed change.* The first run stopped with `no member named 'CR1' in 'SPI_Regs'` ([FAQ entry](../../../../mspm0g3519/FAQ.md#frl-port-stops-with-no-member-named-cr1-in-spi_regs-on-an-sd-card-driver)). `MODIFY_REG(hspi.Instance->CR1, SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_8)` now sets the SPI bit rate (REGISTERS.md); checked by itself on three boards, 10 of 10 in 3 runs each (`test/spi_cr1_check.c`).
- *`timegm`.* TI's headers do not declare it and `libc.a` does not hold it (`tiarmnm` on TI Arm Clang 5.1.1.LTS `libc.a`, checked 2026-12-13: `gmtime` present, no `timegm`), so the link fails ([FAQ entry](../../../../mspm0g3519/FAQ.md#the-build-warns-call-to-undeclared-function-timegm-then-the-link-says-unresolved-symbols-remain)).
- *The three priority macros* a Cortex-M4 FreeRTOS configuration asks its port for (`configUSE_PORT_OPTIMISED_TASK_SELECTION 1`; [`fr_rtos_port.h`](../../st_middleware/freertos/fr_rtos_port.h)). The layer's FreeRTOS port did not define them.
- *`printf` through the program's own `_write`.* The project sends stdout to a software UART. The layer now calls a program's `_write`, and has `puts` and `putchar` (the compiler turns constant `printf` lines into them, and the library's own went to the debugger).
- *GPIO pins on ports the layer drives.* See the [FAQ entry](../../../../mspm0g3519/FAQ.md#an-st-gpio-that-the-pin-step-moved-to-port-c-does-nothing-on-the-g3519). The pin step had moved some of its GPIOs (the count was not saved) to port C of the LP-MSPM0G3519, where the layer's GPIO calls did nothing. The layer's `HAL_GPIO_*` calls now reach port C in a pin-map build and the pin step may use it (2026-12-13, host only).

Its text comes from a bit-banged UART on a GPIO, clocked by a 48 kHz timer interrupt, so the lines also show a layer timer at that rate and the GPIO map working. The hardware UARTs (GPS, modem, satellite radio), both SPI buses and FatFs had nothing to talk to.

**Against the expectation.** Right: 1 of 3 reaches its boot text; the small one compiles clean (60 percent given); the large one stops at the `->CR1` lines with 4 errors; the cause of the medium one's silence was read correctly from the code (80 percent given) and its boot line came in 3 of 3 runs (60 percent given); 28 of 28 files compile after the speed change (85 percent given). Wrong: the medium one built when a failed build was expected (70 percent), and its line was already leaving the chip and was lost for the missing line end. The link needed the FreeRTOS priority macros as well as `timegm` (50 percent given that it would link at once). Text in 3 of 3 runs came only after the `_write`, port C and `--pin` changes, none of which the expectation named (35 percent given).

## What the three runs found

Ranked by how many of the three each one stops.

1. **One TI block per kind of ST peripheral** (medium, large). Closed on the LP-MSPM0G3507, LP-MSPM0G3519 and LP-MSPM0L2228 for UART, I2C and SPI: each ST instance in the CubeMX file gets its own block and pins, proven by the medium application (UART by its output; its two I2C buses initialise and run with nothing wired; SPI routes build only). The LP-MSPM0G5187 (UNICOMM blocks) was closed the same way on 2026-12-11 and ran on the board. Still open: the LP-MSPM33C321A and the small boards, and timer and ADC routes on the LP-MSPM0G5187. On the LP-MSPM0G3519 the timers are done: the 2026-12-10 run of the medium application printed its boot line in 3 of 3 runs with TIM1 on TIMG14 and TIM8 on TIMA0, and the pin step mapped 14 pins and left 0 unmapped (data/results/mspm0g3519.csv, rows `cawfoc-0d00ac3060da-timers-routed`).
2. **Peripheral pins do not come from the intake** (all three). Closed with item 1 for UART, I2C and SPI on the same three boards. On the LP-MSPM0G5187 the intake put I2C1 on PA1 and PA16 while the layer runs I2C on PA8 and PA9; the report prints both.
3. **The generated SysConfig file cannot be compiled with the layer header in force** (LP-MSPM0G3519). Settled as a check: `frl port` runs SysConfig on `pins/port.syscfg` and the report says whether TI's tool accepts the pin choice. The image is still built with the board's `selftest.syscfg`, because an ST program never calls SysConfig's set-up code.
4. **Direct register writes** (large). The SPI speed change through `CR1` is carried. Every other register write still stops at the compiler (REGISTERS.md); an MSPM0 block has no member of the ST register's name.
5. **Calls with no declaration** (medium, large). The projects' GCC accepts them with a warning, and so does this build; the linker still has to find each function, and the report lists them. `timegm` is now in the layer.
6. **`configUSE_NEWLIB_REENTRANT 1`** (large). TI's C library is not newlib ([FAQ entry](../../../../mspm0g3519/FAQ.md#what-does-configuse_newlib_reentrant-1-do-to-a-freertos-project-on-the-g3519)). A one-word stand-in, [`reent.h`](../../st_middleware/freertos/reent.h), lets the kernel build; per-task `errno` is lost. The large application runs with it.
7. **An RTOS image prints on a board**: the large application's `sdTask` line, 3 of 3 runs.

## Open

Ranked by what stops a customer's project next:

1. The side-by-side run with the display wired to the NUCLEO-G071RB and the LP-MSPM0G3507 (`test/side_by_side/run_both.sh`; wiring picture `docs/arrivals/img/nucleo-g071rb-oled.png`). The no-display run is done.
2. Complementary-only timer channel. The pin step now enables it in the SysConfig script and SysConfig accepts it (G3507 and G3519), but SysConfig also claims a main-output pad for that channel (it picked PA10) and no property turns that off; the generated comment says so.
3. A scope on a PWM pad of the LP-MSPM0G3507 or LP-MSPM0L2228: capture shows edges and timing, not voltage. Why the GPIO data-in stays flat while a timer drives the pad on those two chips is not known.
4. Timer and ADC routes on the LP-MSPM0G5187 (UART, I2C and SPI routes now ran: 7 of 7, 3 runs).
5. Input capture on compare channels 2 to 4 (`stm32_hal_mspm0.c`, and `stm32_hal_mspm33.inc`, fixed the same day): no board has seen an edge on a pad. The MSPM33's channel-3 PWM interrupt ran (self-test T22).
6. EXTI and event input modes now turn the pad's output driver off, as on ST (MSPM0 and MSPM33 files); self-test T2 pends its interrupt through the GPIO's own set register, so the pad-to-interrupt path is not tested without a wire. `HAL_I2C_ERROR_AF` is defined as 4 (: it had a made-up value, so `HAL_I2C_GetError` printed 25077 after a NACK). On the LP-MSPM0L2228 with no pull-ups a NACK shows as `HAL_TIMEOUT` with error 0 (: cause not looked at; [FAQ entry](../../../../mspm0l2228/FAQ.md#sts-hal_i2c_geterror-reads-0-after-a-nack-on-the-lp-mspm0l2228-and-the-call-returned-hal_timeout)). The `HAL_UART_Transmit_IT` end-of-transmit window was read and is not a race (no change). Expectation and runs: `EXPECTATION-gpio-exti-driver-2026-12-11.txt`, `RESULTS-ROWS-2026-12-11-exti.csv` (rows not yet folded into `data/results`).
7. The UART flag check on the LP-MSPM0G3519 (`examples/run_uart_flags.sh mspm0g3519 3`; no wire). It passed 8 of 8 on the LP-MSPM0G5187 and LP-MSPM0L2228.
8. Timer trigger output: the LP-MSPM0G3519 and LP-MSPM0L2228 pass 8 of 8 in 3 runs each. Dead time and break on both: **9 pass, 2 fail, 1 skip in 3 of 3 runs** (wanted 11 pass, 1 skip). D7 (`off_state_low_while_latched`) and D9 (`ocn_low_inverts_cmpl`) read the timer's pad back through its own input and see no edges (G3519 1 in 2000 reads, L2228 0): the same flat GPIO data-in as item 3. The gap itself still needs a scope on the complementary pair. Before 2026-12-13 neither board could run the check: the pin map's port-C marker (`GPIOC` = 0x43) leaked into SysConfig's `ti_msp_dl_config.c`, so `SYSCFG_DL_initPower` stored to a wrong address and hard-faulted at boot (). Fixed in `build.sh` and `stm32_hal_mspm0.h` (`FR_SDK_CONFIG_TU`: that file now sees the SDK's own `GPIOC`); all 13 targets build and `kick.sh` passes on the G5187, G3519 and L2228 (`logs/<board>/kick-sdkcfg-20261213*`). Rows: `RESULTS-ROWS-2026-12-13-bench.csv`.
9. Closed 2026-12-13: the UART flag check and the VREFBUF check on the LP-MSPM0G3519 each passed 8 of 8 in 3 runs again. Still open: break and lock with one wire (`WIRE=1 examples/run_tim_deadtime.sh <board>`), and the self-test, 3 runs each, on the boards with no kick tier that have not run it. The LP-MSPM0G5187 `st_rcc_ll_pll` silence is closed 2026-12-13: the example prints nothing by design (built without `FR_TRACE_BSP`); MCLK 56 MHz, ULPCLK 28 MHz and a toggling LED in 3 of 3 runs, no layer fault (`EXPECTATION-rcc-ll-pll-2026-12-13.txt`, `logs/mspm0g5187/rcc-pll-2026-12-13/`).
10. Port C of the LP-MSPM0G3519 on a board. Done on the host 2026-12-13: `HAL_GPIO_*`, port power in `HAL_Init` and the GPIO vector reach port C in a pin-map build, and the pin step may use it ([FAQ entry](../../../../mspm0g3519/FAQ.md#an-st-gpio-that-the-pin-step-moved-to-port-c-does-nothing-on-the-g3519)); the three G3519 projects that now map pins to PC (ghost 2, cnc 12, lipow 7) compile as before, and a self-test built with a pin map from cnc links. No board has driven or read a PC pin from the layer. `LL_GPIO_*` calls still do not go through the pin map. Expectation and numbers: `EXPECTATION-layer-names-2026-12-13.txt`, "Layer names (2026-12-13)" below.
11. Debug from the exported CCS project, by hand. Before that: `ccs_export.py` forced the layer header and `FR_ST_PINMAP` on every file, including the `ti_msp_dl_config.c` SysConfig writes inside CCS, so the pin map's `GPIOC` marker reached it (the G3519 and L2228 hard-faulted in `SYSCFG_DL_initPower` with `build.sh` until 2026-12-13,). **Fixed in the export 2026-12-13**: the project-level compiler options now hold only what the SDK's own code needs, and every file the export lists carries the full option list as its own; the generated file is not listed, so it builds with the project-level list and sees the SDK's `GPIOC`. Proof, headless CCS 21.0.1, CawFOC on the LP-MSPM0G3519 with a pin map: `SYSCFG_DL_initPower` in the built `ti_msp_dl_config.o` stores through `0x400A4800` (port C's base plus the power register offset) after, `0x00000843` (marker 0x43 plus the same offset) before; flash image unchanged, because an ST program never calls `SYSCFG_DL_init`, so the function is not linked here. It matters for a project that calls it. Not built or run in CCS with a board, and no debug session (CCS-EXPORT.md, EXPECTATION-ccs-sdkcfg-2026-12-13.txt, `logs/2026-12-13/ccs-sdkcfg/`). Still open: pressing Debug in the window, and a CCS project that calls `SYSCFG_DL_init` run on a board.
12. A C++ application on a board. One public C++ project builds (`cpp_canal`, a tutorial); the larger two stop on register writes and names the layer lacks, not on C++. The CCS export takes C++ files since 2026-12-11 (see CCS-EXPORT.md); it builds headless in CCS (`cpp_canal`, 2026-12-11); nobody has debugged it.

## Limits

- Three applications, one board each, 3 runs each, nothing wired to any of them.
- "Carried" means the layer has a real body, not that it behaves; the "Ran" column says a passing board test of the layer makes that call (outside its build-option blocks), on some board; it does not say a check looked at that call, or that it ran on the board in the report.
- The stand-in check sees linked functions and macros. A stand-in inside a `static inline` body in a header can be listed as carried.
- The ST-side size is this tool's own GCC build of the project, not the author's. A project with several FreeRTOS heap files gets `heap_4.c`, which is a guess no real project has tested.
- The instance warning is by kind and count. It does not yet know which ST timers share a chip timer on each board.
- With routes, an ST name the CubeMX file does not list has no pins: its Init call returns `HAL_ERROR` ([LP-MSPM0G3507 FAQ entry](../../../../mspm0g3507/FAQ.md#st-pins-stay-where-they-were-or-an-init-call-returns-hal_error-with--dfr_st_pinmap)). One I2C and one SPI handle are tracked for a clock change after Init (the last one initialised).
- The console UART is a reading of the source text. A program that prints through a pointer set at run time, with no handle named in a call, gets the pin step's guess.
- C++ is compiled and linked, but no C++ application has run on a board. TI's C library has no `strnlen`, `strlcpy`, `strtok_r`, `itoa` or `utoa` (`libc.a` read with `tiarmnm`, see "C library names" in the run record); the first three have weak bodies in the layer since 2026-12-11, the last two do not ([FAQ entry](../../../../mspm0g3519/FAQ.md#the-link-says-unresolved-symbols-remain-for-strnlen-strlcpy-or-strtok_r)).
- ST's USB device and host libraries are not built. They are under ST's SLA0044 licence, whose clause 4 allows use only on or in combination with a processing unit device made by or for STMicroelectronics.

Tests: `tools/tests/test_frl_port.py` (host only).

## Run record

The sections below are the dated build notes, oldest answer first within each topic. Each was measured on the day it names, on the layer as it was then; where a number differs from the table of the 19 projects, the image table at the top or the round 3 section, those are the latest. Host only unless a section says it ran on a board.

### The gaps, ranked from the three reports (2026-12-11)

From the reports of 2026-12-11 ([logs/2026-12-11/apps/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/portability/shim/stm32hal_on_mspm0/port/logs/2026-12-11/apps)), host builds on the current layer. Expectation: EXPECTATION-native-plan-notes-2026-12-11.txt. Every project compiles and links with 0 lines changed, so the ranking is by what can make a running program behave differently, most likely first.

| Rank | Gap | Seen in | What the report says now |
|---|---|---|---|
| 1 | UART status flags read through `__HAL_UART_GET_FLAG` were always 0, and `__HAL_UART_CLEAR_OREFLAG` cleared nothing | large (`atmodem.c`, its overrun guard) | Closed as a build on 2026-12-11: the macros read and clear the chip's flags (REGISTERS.md), and the large report has 0 touches that compile and do nothing, 51 carried calls and 7 stand-ins (there were 2, 49 and 9). Not run on a board |
| 2 | Timer trigger output (`HAL_TIMEx_MasterConfigSynchronization`) and dead time and break (`HAL_TIMEx_ConfigBreakDeadTime`) were accepted and not applied | medium (TIM1 and TIM8 ask for `TIM_TRGO_OC4REF`; TRGO is the timer's trigger output signal); large asks for no trigger | Closed in part as a build on 2026-12-11 (REGISTERS.md, "Timer trigger output and dead time"): an ADC that names the timer as its trigger is started by the timer through the chip's event channel (UPDATE, OC1, OCxREF); dead time is set on the advanced timer; break, off-state enable and lock return `HAL_ERROR`. The report marks both calls "in part". The kick gate passes on three boards with the new code; the new features themselves have not run on a board |
| 3 | The clock: 84 MHz and 168 MHz asked, 80 MHz given | all three | A verdict line; code that counts CPU cycles runs 1.05 or 2.1 times slower |
| 4 | Carried calls no board run has made in a passing test: 8, 15 and 23, most of them clock-enable macros; the rest are `HAL_TIM_IRQHandler`, `HAL_UART_IRQHandler`, `HAL_UART_GetState`, `HAL_RCC_GetClockConfig`, `HAL_RCC_GetPCLK2Freq`, the two timer interrupt macros and the two UART flag macros | all three | A verdict line. The count was 19, 29 and 35 while it left out the calls the kick-the-tires images make (`HAL_Init`, `HAL_Delay`, `HAL_UART_Init`) |
| 5 | One block per ST instance on the LP-MSPM0G5187 (UNICOMM) | small's board; any project with two UARTs, I2C or SPI buses | Closed for UART, I2C and SPI as a host build on 2026-12-11, and ran on the board the same night after a hard-fault fix (7 of 7 in 3 runs): with a pin map each ST instance gets a UNICOMM block of its own in the mode it needs, on pads that block carries (UC0 and UC1 UART or I2C, UC2 SPI, UC3 UART or SPI; pads from the device data, checked against the SDK header). The instance warning goes away when every instance is placed and stays, with the reason, for one that finds no block ([FAQ entry](../../../../mspm0g5187/FAQ.md#the-frl-port-report-says-will-not-work-as-written-for-an-st-uart-i2c-or-spi-instance-on-the-lp-mspm0g5187); four blocks: at most three UARTs, two I2C buses, two SPI buses, four instances in all). Timers and ADC channels still do not route on this board. `examples/run_unicomm_routes.sh 3` has not run. Expectation: EXPECTATION-g5187-routes-2026-12-11.txt |
| 6 | `HAL_TIM_ConfigClockSource` accepts any source and counts the chip clock | all three, all with `TIM_CLOCKSOURCE_INTERNAL` | Stand-in; harmless as these projects call it |

Closed in the tool on 2026-12-11, host only: `__HAL_PWR_VOLTAGESCALING_CONFIG`, which CubeMX writes into every STM32F4 project, was reported as "the dangerous case" in all three; DriverLib's SYSCTL for the MSPM0 has no core-voltage setting, so it is counted with the clock enables. The stand-in list in the verdict leaves those out and the table says what each remaining stand-in costs. The large application has an ST-side size (the build keeps the one FreeRTOS heap file a project has). `native_plan.py` names every call it finds no DL_ call for (NATIVE.md). "Ran" in the call tables also counts a call that the self-test, busy-system or robustness image of `kick.sh` makes; wildcard rows of the call table (`HAL_IWDG_*`) still count for no single call.

### Where the 19 outside projects stand (2026-12-11, after round 3)

This table carries the round 3 numbers from `logs/2026-12-11/round3/SUMMARY.md`, measured later the same day on the final layer; "Round 3 of the tool, on the 19 projects" below says what changed. The tables in the sections after this one were measured earlier the same day, before the counting and intake fixes, and are kept as the record of each step. Host only: "compiles" and "builds", nothing ran on a board. Reports: `logs/2026-12-11/final/<project>/` (first sets and C++) and `logs/2026-12-11/more-apps2-fixed/<project>/` (set 2).

**Intake and counting fixes.** The source list of a Makefile (`C_SOURCES`, with simple variables and `$(wildcard)` expanded) or a Keil project is matched by path, so a file of the same name in another folder is not taken in. When the project states no list, the report says that the whole folder was walked. Folders that start with a dot, and `Debug`, `Release`, `build` and `cmake-build-*`, are never read. The check uses the build's own warning flags (`-Wall`), so a line that stops the build stops the check. When the build still fails, its `error:` lines are listed in the report. "Lines a person must change" counts distinct source lines, and the number of compiler messages is shown beside it when it differs. Empty submodule folders are named at the top of the report. Middleware that the CubeMX file enables and the repository does not carry (FreeRTOS, USB device, and so on) is named in one line, and its "header not found" errors are grouped under it and not counted as lines to change. No empty `suggested.patch` is written. Expectation: EXPECTATION-intake-faults-2026-12-11.txt.

| Project | ST family | Board | Files that compile | Lines to change | Lines with a suggestion | Lines left after the patch | Files that compile after the patch |
|---|---|---|---|---|---|---|---|
| plc | F3 | mspm0g3519 | 27 of 77 | 31 | 0 | 31 | 27 |
| f103can | F1 | mspm0g3507 | 2 of 6 | 84 | 10 | 74 | 2 |
| modbus | F4 | mspm0g3507 | 16 of 18 | 3 | 3 | 0 | 18 |
| watch | F4 | mspm0g3519 | 192 of 198 | 5 (7 more are the project's own bug) | 6 | 1 | 195 |
| kiisu | G4 | mspm0g3507 | 5 of 9 | 56 | 18 | 38 | 5 |
| ghost | L4 | mspm0g3519 | 4 of 6 | 14 | 0 | 14 | 4 |
| g4buck | G4 | mspm0g3519 | 12 of 15 | 6 | 0 | 6 | 12 |
| g030fan | G0 | mspm0g3507 | 15 of 16 | 25 | 0 | 25 | 15 |
| canal (C++) | F4 | mspm0g3507 | 6 of 6 | 0 | 0 | 0 | builds: 16.1 kB flash |
| wifi (C++) | F1 | mspm0g3507 | 4 of 5 | 13 | 2 | 11 | 4 |
| cnc (C++) | F4 | mspm0g3519 | 7 of 12 | 14 | 2 | 12 | 7 |
| am32bl | F0 | mspm0g3507 | 1 of 3 | 32 | 2 | 30 | |
| ledclock | L0 | mspm0g3507 | 5 of 9 | 14 | 0 | 14 | |
| cdstep | G0 | mspm0g3519 | 2 of 20 | 36 | 0 | 36 | |
| lipow | G0 | mspm0g3519 | 13 of 24 | 16 | 0 | 16 | |
| stick | F7 | mspm0g5187 | 22 of 23 | 10 | 1 | 0 | 23 (builds: 48.1 kB flash, 7.2 kB RAM) |
| openecg | H7 | mspm0g3507 | 19 of 34 | 52 | 24 | 20 | 20 |
| qdrive | G4 | mspm0g3507 | 16 of 30 | 0 (12 held by middleware not in the repository) | 0 | 0 | |
| gpstrk | F0 | mspm0g3507 | 5 of 7 | 0 (14 more are the project's own bug) | 14 | 0 | 7 (builds: 24.5 kB flash, 1.6 kB RAM) |

One of the 19 builds as fetched (canal). With the suggested patch, three more compile every file and link: the Modbus node (23.4 kB of flash; see "How far a project gets after the patch"), gpstrk and stick. The watch reads 192 of 198 as fetched where it read 196 before: four files pass `NULL` as an integer, which the build rejects and the old check let through. The three applications of the acceptance set compile every file with 0 lines: 12 of 12, 15 of 15 and 28 of 28 files, 28.3, 43.2 and 75.4 kB of flash on the final layer.

### Eight more projects (2026-12-11)

Eight public projects the tool had never seen, on six ST families, host only. None compiles every file; three are within six lines. Reports: `logs/2026-12-11/more-apps/` (start at `SUMMARY.md`). Expectations: `EXPECTATION-more-apps-*-2026-12-11.txt`.

| Project (fetched, never copied here) | Part | What it is | Board | Files that compile | Lines to change | Calls: carried, stand-in, missing | Register touches: carried, does nothing (not harmless), no compile, unchecked |
|---|---|---|---|---|---|---|---|
| `DanielMartensson/STM32-PLC` (OpenSourceLogger folder) at dfeea117c864, MIT | STM32F373VBTx | data logger: SDADC with DMA, input capture, encoder, CAN, USB | mspm0g3519 | 27 of 77 | 31 | 128, 42, 9 | 39, 3, 9, 29 |
| `embeddedalpha/STM32F103_CAN_Project` at 9d16da429045, no licence stated | STM32F103C8Tx | CAN and UART by register writes only | mspm0g3507 | 2 of 6 | 115 | 7, 4, 0 | 2, 0, 39, 5 |
| `eziya/STM32_HAL_FREEMODBUS_RTU` at 92d0a1b8fc6d, no licence stated | STM32F407VGTx | FreeRTOS and FreeModbus RTU on USART2 and TIM7 | mspm0g3507 | 16 of 18 | 3 | 35, 11, 0 | 19, 7, 3, 0 |
| `No-Chicken/OV-Watch` (Software/OV_Watch) at 9b5806531214, GPL-3.0 | STM32F411CEUx | smart watch: FreeRTOS, LVGL, ADC with DMA | mspm0g3519 | 196 of 198 | 5 | 71, 11, 0 | 42, 3, 1, 0 |
| `kiisu-io/kiisu4-companion-fw` at 58a20ca3c688, Apache-2.0 | STM32G431CBUx | companion firmware, mostly LL drivers | mspm0g3507 | 4 of 9 | 83 | 37, 62, 3 | 9, 15, 51, 1 |
| `ilkaycoskan/GhostSentinel` at f9c0cc7412bb, MIT | STM32L476RGTx | low-power node: Stop 2, LPTIM, LPUART, FreeRTOS | mspm0g3519 | 4 of 6 | 25 | 59, 23, 1 | 29, 8, 14, 0 |
| `mxyxbb/STM32G474-BUCK-Converter` at 3fe2e068e077, no licence stated | STM32G474CETx | buck converter: HRTIM, ADC, DMA (Keil project) | mspm0g3519 | 12 of 15 | 6 | 28, 22, 1 | 6, 0, 4, 0 |
| `Siberianlonewolf/vscode_g030_fan` at d992a93cb7a3, no licence stated | STM32G030F6Px | fan controller, timers by register | mspm0g3507 | 15 of 16 | 45 | 37, 7, 0 | 13, 0, 24, 0 |

Ranked by what stops the compile:

| Rank | What stops the compile | Projects (of 8) | Distinct lines | Where | Next move |
|---|---|---|---|---|---|
| 1 | A direct register write to a field the MSPM0 has no equivalent for (`GPIOA->CRH`, `USART2->DR`, `TIM3->CCR1`) | 7 | 155 | f103can 60, kiisu 43, g030fan 25, ghost 14, watch 5, g4buck 5, modbus 3 | A suggested-patch mode: the mechanical ones (`USARTx->DR`, `GPIOx->BSRR/BRR/ODR/IDR`, `TIMx->CCRn/ARR/CNT`) have a HAL call that carries. Built 2026-12-11 (next section): 26 lines of the 155. |
| 2 | A register bit name or type the layer does not define (`CAN_HandleTypeDef`, `RCC_APB1ENR_CAN1EN`) | 5 | 123 | f103can 42, kiisu 34, g030fan 20, plc 18, ghost 9 | Mostly follows rank 1: the names sit on the same lines. bxCAN has no carried route (the MSPM0G has MCAN). |
| 3 | A call the layer does not have | 4 | 14 | plc 9 (`HAL_CAN_IRQHandler`, SDADC and TIM19 clock macros), kiisu 3 (VREFBUF), ghost 1 (`HAL_RCCEx_EnableMSIPLLMode`), g4buck 1 (`HAL_HRTIM_WaveformCounterStart`) | VREFBUF and the MSI PLL mode can be honest stand-ins; HRTIM and SDADC have no part on these boards. |
| 4 | A header the project does not carry | 3 | 6 | plc 4 (USB device headers), f103can 1, kiisu 1 (the chip header by its exact name) | Answer an include of `stm32<part>.h` from the layer. USB device stays out. |
| 5 | The project's own name clashes with a layer name | 1 | 11 | f103can (`CAN`) | `fr_project_names.h` clears it only when the project's chip header is there to check against; this project has none. |

What the layer gained from this set (builds only, no board run): `HAL_ADCEx_MultiModeConfigChannel` returns `HAL_OK` for independent mode and `HAL_ERROR` for any dual mode; the legacy timer names (`__HAL_TIM_SetCompare`, `GetCompare`, `SetCounter`, `GetCounter`, `SetAutoreload`, `GetAutoreload`, `__HAL_TIM_PRESCALER`); and `fr_project_names.h`, which `frl port` writes into `<out>/pins/` to clear a layer instance name the project uses as its own. The 13 gate images are byte for byte the images of the commit before.

### Eight more projects, set 2 (2026-12-11)

Eight more public projects on families the first sets did not cover (F0, L0, G0 with HAL, F7, H7, and a G4 motor controller on CMake with FreeRTOS CMSIS-V2), run from a frozen copy of the tool. Host only. Reports, the ranked causes and the missing calls by name: `logs/2026-12-11/more-apps2/SUMMARY.md`. Expectation: EXPECTATION-more-apps2-2026-12-11.txt.

- One of eight compiles every file (a GPS tracker on an F051, 9 of 9), and its build then stops on 12 lines of the project's own code. None of the eight builds. Four are within 18 lines.
- The F7 and H7 projects are not far off: 20 of 23 files and 16 lines, 19 of 34 files and 52 lines. No Cortex-M7 or cache name stopped anything.
- Direct register use is again the top cause: 143 of 264 distinct rows, in 4 projects.
- New causes this set shows: ST middleware that the repository does not carry (22 rows in 3 projects), L0 data EEPROM and low-power calls, `HAL_TIM_Encoder_Init` and its start calls, `HAL_ADCEx_InjectedConfigChannel`, the ADC temperature and VREFINT macros, and `malloc` or `free` used without `<stdlib.h>`. No call is missing in two projects.
- The set showed seven faults in the tool itself (`SUMMARY.md`, "Tool faults seen"): sources taken that the Makefile does not build, Eclipse scratch files taken as sources, a build failure reported as 0 lines to change, messages counted as lines, empty submodule folders not flagged, middleware named in the CubeMX file not reported, and an empty patch file. The numbers in that summary are as measured, with these faults in them.

### Suggested changes (2026-12-11)

`frl port` now lists, for each error line that is a mechanical register access, the original line and a replacement that compiles against the layer. It writes the set as `<out>/suggested.patch` (paths relative to the project folder, apply with `patch -p1`). The project is never edited. Code: [`suggest.py`](suggest.py). Expectation written first: EXPECTATION-suggest-2026-12-11.txt, with an "Against the expectation" block at its end. Reports and patches: `logs/2026-12-11/suggest/<project>/`. Nothing here is a hardware result: a replacement compiles, it has not run.

What it rewrites, and only on a line the compiler already rejected:

| Access | Replacement | When it is certain |
|---|---|---|
| `USARTx->DR` read, plain write | `RDR`, `TDR` | always (the layer carries both) |
| `GPIOx->BSRR` set or reset | `HAL_GPIO_WritePin` | a `<< 16` is a reset (any value, cut to 16 bits); a set needs a value shown to be below 0x10000 (a pin label, a `GPIO_PIN_n`, `& 0xFFFF`, a `uint16_t` declaration) |
| `GPIOx->BRR`, and `ODR` with `or`, `and-not` or `xor` assignment | `HAL_GPIO_WritePin`, `HAL_GPIO_TogglePin` | always, the mask cut to 16 bits |
| `GPIOx->IDR & PIN` | `HAL_GPIO_ReadPin` | one named pin, in an expression the rewrite can place |
| `TIMx->CCRn`, `ARR`, `CNT` read or plain write | `__HAL_TIM_GET/SET_COMPARE`, `_AUTORELOAD`, `_COUNTER` | the project has exactly one `h.Instance = TIMx`; otherwise the report says no handle was found |
| `RCC->xxxENR \|= RCC_xxxENR_<X>EN \| ...`, `SET_BIT(RCC->xxxENR, RCC_xxxENR_<X>EN \| ...);` | `__HAL_RCC_<X>_CLK_ENABLE();` for each name | a plain set of enable bits on the register that owns them (the `|=` form and the `SET_BIT(RCC->xxxENR, bits);` macro, as a statement of its own), and every name is a GPIO port, AFIO or a peripheral the layer has a clock gate for; the layer powers peripherals on itself, so the macro is a stand-in for ports and a real gate for TIM, UART, I2C, SPI and ADC |
| `TIMx->SR`, `CR1`, `DIER` | `__HAL_TIM_GET_FLAG`, `__HAL_TIM_CLEAR_FLAG`, `__HAL_TIM_ENABLE`, `__HAL_TIM_DISABLE`, `__HAL_TIM_DISABLE_IT` | the project has one handle for that timer, and the line tests or clears the update flag alone, sets or clears CEN alone, or clears UIE alone (unit tests only: no line in the eight projects) |

Everything else (bxCAN, `CRL` and `CRH` pin configuration, RCC enable bits, EXTI, flash, timer status and control, SPI, HRTIM, missing calls and headers) is listed as "needs a person", grouped by peripheral with a one-line reason. A line with two accesses is rewritten whole or not at all.

`--try-suggested` applies the patch to copies under `<out>/try` (through a clang file overlay, so headers count too), runs the check again and reports lines to change and files that compile, before and after. `--patch-context N` sets the context lines of the patch; the saved logs use 0, so they hold only the changed lines.

| Project | Lines to change before | Lines with a suggestion | After | Files compile before, after |
|---|---|---|---|---|
| plc | 31 | 0 | 31 | 27 of 77, 27 of 77 |
| f103can | 130 | 10 | 115 | 2 of 6, 2 of 6 |
| modbus | 3 | 3 | 0 | 16 of 18, 18 of 18 |
| watch | 5 | 4 | 1 | 196 of 198, 197 of 198 |
| kiisu | 90 | 18 | 70 | 5 of 9, 5 of 9 |
| ghost | 24 | 0 | 24 | 4 of 6, 4 of 6 |
| g4buck | 6 | 0 | 6 | 12 of 15, 12 of 15 |
| g030fan | 45 | 0 | 45 | 15 of 16, 15 of 16 |

35 lines in 4 of the 8 projects get a suggestion. The second round added the clock enable and timer status rows; its reports and patches are in `logs/2026-12-11/suggest2/<project>/` (expectation: EXPECTATION-suggest2-2026-12-11.txt) and are the current ones.

Clock disable and reset lines get no patch, and neither do the other CMSIS macros on a clock register: `CLEAR_BIT` and `CLEAR_REG` are a disable, `MODIFY_REG` clears and sets in one step, `WRITE_REG` clears every other gate, and `READ_BIT` reads a gate back that the layer does not have. Each gets its reason in the report. The layer's disable macros do nothing for a GPIO port and count users for other gates, so a disable is not the same step as in ST. Setting UIE gets none either, because the layer's `__HAL_TIM_ENABLE_IT` also enables the timer's NVIC line. `EGR` and `PSC` have no macro that does the same thing; a read or a write of such a register gives "needs a person" with the reason and never stops the tool (unit tests for `EGR` write, read and compound, and for registers the compiler names under a timer error that the rewrite has no macro for). `CRL` and `CRH` pin configuration gets no patch; the report shows the pins and modes a line sets when the bits are named or the value is a literal. A timer set through `LL_TIM_*` calls or through registers only has no HAL handle, and the report says which. `USARTx->SR` reads already compile on the layer and need no change.

Two projects get whole files back. Most register lines stay with a person: `GPIOx->CRL` and `CRH`, bxCAN and flash are the large groups. g030fan has seven mechanical timer lines and no timer handle for TIM16 or TIM17, so none gets a patch. The three applications of the acceptance set still compile 12 of 12, 15 of 15 and 28 of 28 files with 0 lines to change.

Chip headers by exact part name: a project that includes `stm32g431xx.h` or `stm32f103xb.h` and does not carry it (ST's copy is a vendored folder the build leaves out) got "file not found", which stops the compile of that file at its first error. `frl port` now writes a forwarder of that name into `<out>/pins/` that includes the layer's header, for names of that shape only (never USB or middleware headers). It showed lines the old report never listed: 15 more in f103can's Console.c and 7 more in kiisu's `stm32g4xx_it.c`, and moved one kiisu file to compiling.

Tests: `tools/tests/test_port_suggest.py`.

### How far a project gets after the patch (2026-12-11)

With `--try-suggested`, when every file compiles with the patch, `frl port` goes on and builds the image from the patched copies (`<out>/build-patched`), the way it builds an unpatched project. The project folder is never touched. The report gets a block "With the suggested patch applied to a copy" with the stage reached: `check` (files still fail), `build` (every file compiles, the build or link stops, with the compiler's `error:` lines or the undefined names) or `image` (linked, with flash and RAM bytes). `port-report.json` has `stage_reached` with `as_fetched` and `patched` (intake, pins, check, build, image) and the details under `suggested.patched`. A project with no certain suggestion has no patched block. "Compiles", "builds" and "links" are all this says: nothing ran on a board.

Of the 19 outside projects, 1 links as fetched (canal) and 1 more links with the patch: the Modbus node (F4, FreeRTOS), 23.3 kB of flash and 4.7 kB of RAM in this after-patch run; round 3, later the same day, gave 23.4 kB of flash as the layer grew (see the round 3 section). Seven have a suggestion and still fail the compile after it; ten get no suggestion. The first patched Modbus build stopped on `core_cmFunc.h` (; [FAQ entry](../../../../mspm0g3519/FAQ.md#the-patched-modbus-project-stops-at-core_cmfunch-not-found)), a CMSIS 4 header that ST's CMSIS-RTOS v1 header includes and the project keeps in its vendored `Drivers/CMSIS` folder. `frl port` now answers it from `pins/` with a forwarder to the SDK's `cmsis_compiler.h`. The Modbus report still lists seven register touches that compile and do nothing and five stand-in calls, so the image says nothing about whether the node answers. Table and details: `logs/2026-12-11/after-patch/SUMMARY.md`. Expectation: EXPECTATION-after-patch-2026-12-11.txt.

### C++ sources (2026-12-11)

`frl port` takes C++ files since 2026-12-11. Expectation written first: EXPECTATION-cpp-2026-12-11.txt, with an "Against the expectation" block at its end. Reports: `logs/2026-12-11/cpp/<project>/`. Host only: nothing here ran on a board.

What changed in the tool:

- **Intake.** `.cpp`, `.cc` and `.cxx` files count as the project's own sources, and a folder with only `.hpp`, `.hh` or `.hxx` headers is an include folder. A CubeMX Makefile lists them under `CPP_SOURCES`, a Keil `.uvprojx` lists them in its file groups, and a CubeIDE `.cproject` or a CMake project has no list, so every one under the project is taken (ST's HAL and middleware folders stay out).
- **Compile check.** Each C++ file is compiled alone with TI Arm Clang, the same `tiarmclang` as for C (it picks the language from the extension), as `-std=gnu++14 -fno-exceptions -fno-rtti -fno-threadsafe-statics`. The language standard comes from the project when it names one (`-std=` in a Makefile or CMake file, `CMAKE_CXX_STANDARD`, a CubeIDE dialect option), and `-fexceptions` or `-frtti` in a project file keeps that feature on. The call and register scans read the C++ files and headers.
- **Build.** [`build.sh`](../build.sh) and [`build_rtos.sh`](../../st_middleware/freertos/build_rtos.sh) give the flags in `FR_CXXFLAGS` to C++ sources only. The link line is the one for C: TI's linker driver finds the C++ library, the `.init_array` section is in the linker file, and a global constructor, `new`, a virtual call, `std::vector`, `std::string` and `std::sort` linked on the LP-MSPM0G3507 and, with a C++ file added to the large application, on the LP-MSPM0G3519 with FreeRTOS.
- **ST-side size.** A project without a Makefile is built with `arm-none-eabi-g++` and each file is given its own language.
- **Linkage.** A name that start-up code or the layer reaches by its C name (`TIM7_IRQHandler`) and that a `.cpp` file defines without `extern "C"` is listed in the report (): the weak C version stays in force and the function is never called, because C++ gives the new function a mangled name that start-up code does not look up. Names the layer's header declares (the HAL callbacks) keep C linkage when defined later, so only the others are caught.

The layer header under C++: no edit needed. The calls, macros and handle types of a CubeMX C++ application compile with `-std=gnu++14`, `gnu++17` and `gnu++20` (a probe with timers, ADC, I2C, SPI, DMA, UART macros, templates and classes; `__HAL_LINKDMA`, positional and designated initialisers of the handle `Init` structs, casts from `void *` and enum casts included). The public header, the LL header and the compat and more headers carry their `extern "C"` guards. Two differences from C, neither in the header: with `-std=gnu++20` DriverLib's `dl_adc12.h` gives one `-Wdeprecated-enum-enum-conversion` warning (not an error), and C++ has no implicit declarations, so a call of a C library function that TI's library does not declare is an error in a `.cpp` file where a `.c` file only gets a warning (and then stops at the link when the library lacks the function; see "C library names" below). A direct register access (`GPIOA->BSRR`) stops in C++ as it does in C.

| Project (fetched, never copied here) | Part | Licence | Board | Files that compile | Lines to change | Built | Image |
|---|---|---|---|---|---|---|---|
| `alcidesramos/cpp_canal` at 423dfb2c3266 (CubeIDE; `main.c` calls `cpp_main` and `cpp_while`) | STM32F401CCUx | none stated | mspm0g3507 | 6 of 6 | 0 | yes | 16.1 kB flash, 1.3 kB RAM (ST build: 7.7 and 2.1) |
| `benvonhandorf/wifi_led_matrix` (Firmware/STM32/GraphicsDriver) at bab56db71e85 (CubeIDE) | STM32F103C8Tx | MIT | mspm0g3507 | 4 of 5 | 12 (14 errors) | no | |
| `Wojteyk/CNC_PCB_Firmware` at 255cd91fbbdd (CMake, FreeRTOS, C++17) | STM32F405RGTx | none stated | mspm0g3519 | 6 of 12 | 12 (14 errors) | no | |

What stops the other two, none of it C++: direct register writes (`GPIOA->BSRR`, `htim1.Instance->RCR`, `EGR`, `CNT`), `TIM_CCxChannelCmd` with `TIM_CCx_ENABLE` and `TIM_EGR_UG`, the SDIO handle (`hsd.Init.*`, `SD_HandleTypeDef` is not in the layer), `HAL_RCC_NMI_IRQHandler`, ST's `vApplicationStackOverflowHook` prototype against the layer's, and `strnlen`, the one stop that C++ added (closed 2026-12-11, see below). Every C++ file that stopped did so on one of these lines. The C++ library headers the projects include (`<array>`, `<optional>`, `<string_view>`, `<charconv>`, `<algorithm>`) compile with TI's libc++.

Not done: a C++ project that builds with RTOS and the project's own `.cpp` files (the CNC project stops first), the exceptions and RTTI switches (both stay off), and a board run.

### C library names (2026-12-11)

Expectation written first: EXPECTATION-small-fixes-2026-12-11.txt, with an "Against the expectation" block at its end. Host only: nothing here ran on a board.

TI's C library for the Cortex-M0+ (TI Arm Clang 5.1.1.LTS, `libc.a`) was read with `tiarmnm`, and each name was compiled and linked as C and as C++ (`-std=gnu++14`) through `build.sh` with a call whose arguments the compiler cannot fold.

| Name | In `libc.a` | Declared in `<string.h>` | C | C++ | Done |
|---|---|---|---|---|---|
| `strnlen` | no (only `strnlen_s`; `<string.h>` maps one to the other only with `__STDC_WANT_LIB_EXT1__ == 1`) | no | warning, then `unresolved symbols` at the link | error | declared in `stm32_hal_compat.h`, weak body in `stm32_hal_extra.c` |
| `strlcpy` | no | no | warning, then `unresolved symbols` | error | same |
| `strtok_r` | no | no | warning, then `unresolved symbols` | error | same |
| `strcasecmp`, `strncasecmp` | yes | no (only `<strings.h>`) | builds and links | error | declared in `stm32_hal_compat.h`; no body needed |
| `strdup` | yes | yes | builds and links | builds and links | nothing |
| `itoa`, `utoa` | no | no | warning, then `unresolved symbols` | error | not done: see below |
| `strsep`, `strndup`, `strcasestr`, `memmem` | no | no | not tried | not tried | not done |

 See the [FAQ entry](../../../../mspm0g3519/FAQ.md#the-link-says-unresolved-symbols-remain-for-strnlen-strlcpy-or-strtok_r). A C project that calls one of the three missing names builds its object files and stops at the link. `<strings.h>` itself cannot be the answer for C++: its inline `index` and `rindex` give two errors under `-std=gnu++14` (`strchr` returns `const char *` there), so a project that includes `<strings.h>` in a `.cpp` file stops on TI's header, whatever the layer does.

The bodies are weak: a project that defines its own `strnlen`, `strlcpy` or `strtok_r` wins at the link (tried with the three in a C file), and a body nothing calls is not in the image (the 13 gate images are byte for byte the images of the commit before). The three bodies are tested on the host against the standard behavior: `test/libc_gap_host.sh`.

`itoa` and `utoa` are a few lines each, and are left out on purpose: they are not standard C, projects often define their own with another signature (`void itoa(int, char *)`, `char *itoa(int, char[])`), and a declaration forced in by the layer's header would turn such a project from building into an error. The same holds for the rest of the list. A project that calls them gets "undeclared" in C++ and a link error in C, and the fix is a few lines in the project.

### Timer trigger output and dead time (2026-12-11)

Builds only. Expectation: EXPECTATION-trgo-deadtime-2026-12-11.txt. What each call does, the TRGO table and the dead-time arithmetic: REGISTERS.md.

- Before, an ADC handle with a timer trigger was started in software on every board but the LP-MSPM0G5187, and the program was not told. Now it is started by the timer's event, or `HAL_ADC_Init` or the start call returns `HAL_ERROR` when the layer cannot wire the trigger.
- All 13 gate images changed, so `kick.sh` was run once on the LP-MSPM0G3519, LP-MSPM0G5187 and LP-MSPM0L2228 (each backed up first): self-test, busy system and robustness stages pass on all three (`../logs/<board>/kick-trgo.log`). That is the regression gate for what was there before. It does not exercise the new features.
- The three applications still compile every file and build: flash 27.8, 42.0 and 75.4 kB (they were 27.7, 41.5 and 75.3). The small one reads 28.3 kB since its board, the LP-MSPM0G5187, routes its serial ports from the pin file. Reports: `logs/2026-12-11/apps-trgo/`.
- Board checks written and not run: `examples/run_tim_trgo.sh` (no wire) and `examples/run_tim_deadtime.sh` (register read-back with no wire; the real gap between the two outputs needs a scope or a logic analyzer). Open until a scope says: whether the chip counts dead band before or after the prescaler.
- The LP-MSPM0G3507, LP-MSPM0L1306, LP-MSPM0C1104 and the M33 target have no kick tier; their gate images build and were not run on a board after this change.

### Encoder mode and injected ADC (2026-12-11)

Builds only. Expectation: EXPECTATION-encoder-injected-2026-12-11.txt. Detail: REGISTERS.md and the layer README.

- **Encoder mode** (`HAL_TIM_Encoder_Init`, `_Start`, `_Stop`, `_Start_IT`, `_Stop_IT`): the chip's QEI block on TIMG8 to TIMG11. The LP-MSPM0G3507 and LP-MSPM0G3519 reach one through a pin-map route, the LP-MSPM0L2228 without one. The LP-MSPM0G5187 has no QEI timer, so Init returns `HAL_ERROR` there. No software decoder was built: pin-interrupt edges would be lost at motor-encoder rates. Counts per cycle, wrap and direction are unmeasured.
- **Injected ADC** (`HAL_ADCEx_InjectedConfigChannel`, `_Start`, `_Start_IT`, `_Stop`, `_Stop_IT`, `_PollForConversion`, `_GetValue`, the callback): the MSPM0 ADC has no injected group, so the layer runs a second short sequence in the top four conversion memories with its own sample time, software-started or once per timer event. `HAL_ERROR` for more than four ranks, an offset, auto-injection, discontinuous or queued mode, and always on the LP-MSPM0G5187 and the M33.
- **Not added:** `__HAL_ADC_CALC_TEMPERATURE`, `__HAL_ADC_CALC_VREFANALOG_VOLTAGE` and `VREFINT_CAL_ADDR`. They read ST factory calibration words this chip does not have, so any value would be a guess.
- The 13 gate images are byte for byte the images before the change. The three applications are unchanged (28.3, 42.0 and 75.4 kB).
- On the outside projects: the self-balancing stick and QDrive each lose their one missing call and still stop at the compile check for other reasons; LiPow keeps its three (the ADC macros).
- Open in the tool: the report classes the new calls "carried (definition not located)" because they are built only when the program uses them; `ccs_export.py` does not pass the flags that build them (`-DFR_WANT_ENC=1`, `-DFR_WANT_INJ=1 -DFR_WANT_ADC_IRQ=1`); the M33 build has no such scan.

### VREFBUF, break and lock, inverted complementary output (2026-12-11)

Builds only. Nothing here has run on a board. Expectation and result: `EXPECTATION-equivalents-2026-12-11.txt`. Details and the timing table: the layer's `README.md` and `REGISTERS.md`.

These three calls returned HAL_ERROR. Each now has an equivalent where the chip has one. The code is built only for a program that calls it (`feature_scan.sh`, flags `FR_WANT_VREFBUF` and `FR_WANT_BRK`), so all 13 gate images are byte-identical to the ones before.

| ST call | What the chip has | What still returns HAL_ERROR, and why |
|---|---|---|
| `HAL_SYSCFG_EnableVREFBUF` and the VREFBUF config calls | A 2.5 V internal reference every ADC conversion can read. ST scale 1 on an STM32G4 is 2.5 V, so that scale works. High impedance reads an outside reference on the VREF+ pad. | The 2.048 V and 2.9 V scales: the chip makes 1.4 V and 2.5 V only. Any ST family but the G4: its scale table is not known to the layer. No software rescale, because raw counts reach the program on the DMA and register paths, and 2.9 V would clip. |
| `HAL_TIMEx_ConfigBreakDeadTime`: break, off-state, lock | A fault input on the advanced timer with polarity, a 3, 5 or 8 sample filter, an idle level per output, and a latch. Lock levels 1 to 3 are kept in software. | A timer with no fault block. A break with no fault pad in the pin file. Break 2. Everything on the LP-MSPM0L1306 and the LP-MSPM33C321A, which have no advanced timer with a dead band. |
| `HAL_TIMEx_PWMN_Start`, `HAL_TIMEx_OCN_Start` with `OCNPolarity` low | The complementary pad's own inversion, which sits after the dead band as ST's bit does. The pin file routes `TIMx_CHxN` to the complementary pad on the G3507, G3519 and L2228. | Low polarity with no CHxN pad in the pin file: the layer does not know which pad to invert. |

Trades, stated plainly: the filter length only approximates ST's; the lock is software, so a direct register write is not locked; the DAC takes the VREF+ pad while the reference is on, unproven on silicon.

Bench steps that would prove it, three runs each: `examples/run_vrefbuf.sh <board>` (expects `pass=8 fail=0`, nothing wired) and `examples/run_tim_deadtime.sh <board>` (one wire from the printed break pad to ground for the last check) on mspm0g3519, mspm0g5187 and mspm0l2228. Only a scope shows the dead band itself and the inverted level.

### Round 3 of the tool, on the 19 projects (2026-12-11)

Table and notes: `logs/2026-12-11/round3/SUMMARY.md`; what was ranked and why: `logs/2026-12-11/round3/RANKING.md`. 4 of 19 projects now reach a linked image (2 before): canal as fetched; modbus, gpstrk and stick with the suggested patch. 15 still stop at the compile check.

What the report does now:
- "What is left" is split by cause.
- A line the ST compiler also rejects is listed as the project's own bug, apart from lines to change.
- Certain rewrites exist for `NULL` used as an integer, for a C library name used without its header, and for a register write inside a project macro (suggested at the `#define`).
- Lines from a folder the repository does not carry are held, not counted.
- The ST USB device and USB PD libraries are left out of the build on purpose, and the report says so.
- The call table and the CCS export build the layer with the same on-request flags as `build.sh`, and with the project's ST chip define.

The tail is long: no remaining cause holds back more than a few projects. Three need a layer change, not a tool change (): the layer's own `BSP_LED_*` (one project, openecg; the "4 projects" counted every name that collides with the layer: `putc`, `CAN`, `vApplicationStackOverflowHook`), the `TIM23` name and EXTI register members. Done 2026-12-13, see "Layer names" below.

### Layer names (2026-12-13)

Expectation, written first: EXPECTATION-layer-names-2026-12-13.txt. Host only; no board touched. Tests: `tools/tests/test_st_layer_names.py`.

What changed in the layer:
- A project's own `BSP_LED_Init`, `_DeInit`, `_On`, `_Off` or `_Toggle` wins. `frl port` finds one the project declares or defines and writes `#define FR_OWN_<name> 1` into `pins/fr_project_names.h`; the layer leaves its prototype and body out under that flag. The report says which.
- `TIM18` to `TIM24` exist (OpenECG's time base is `TIM23`); each shares a chip timer like `TIM14`, `TIM16` and `TIM17`.
- `EXTI` has ST's register members (`IMR`, `EMR`, `RTSR`, `FTSR`, `SWIER`, `PR`, the numbered `IMR1` to `FPR3`, `EXTICR`) over a RAM copy. A write compiles and arms no line; the report lists it as "compiles but does nothing" (REGISTERS.md). `LL_EXTI_InitTypeDef` has `Line_64_95`.
- Port C on the LP-MSPM0G3519 (open item 10).

The 13 gate images are byte for byte the images of the commit before (`objcopy -O binary` and `cmp`); nothing here is compiled into a program that has no pin map and no `FR_OWN_*` flag. The ELF files differ only in the build path of their debug info.

The projects, `frl port <project> --to <board> --try-suggested --patch-context 0`, old layer against new, from the commits of the earlier tables (lines to change as the tool counts them):

| Project | Board | Files that compile before to after | Lines to change before to after | After the suggested patch before to after |
|---|---|---|---|---|
| openecg (H7) | mspm0g3507 | 19 of 34 to 24 of 34 | 52 to 43 | 20 to 11 lines, 20 to 25 files |
| f103can (F1) | mspm0g3507 | 2 of 6 to 2 of 6 | 84 to 79 | 74 to 69 lines |
| ghost (L4) | mspm0g3519 | 4 of 6 to 5 of 6 | 14 to 13 | 14 to 13 lines, 4 to 5 files |
| cnc (F4) | mspm0g3519 | 7 of 12 to 7 of 12 | 14 to 14 | 12 to 12 |
| lipow (G0) | mspm0g3519 | 13 of 24 to 13 of 24 | 16 to 16 | 16 to 16 |
| wifi (F1) | mspm0g3507 | 4 of 5 to 4 of 5 | 13 to 13 | 11 to 11 |

None reaches a linked image. cnc, lipow and wifi do not use the changed names (their collision lines are `putc`, `CAN` and `vApplicationStackOverflowHook`); on the G3519 the pin step now maps 2 of ghost's pins, 12 of cnc's and 7 of lipow's to port C, with the same line counts.

### The four boards with no kick tier, after the timer change (2026-12-11)

`logs/2026-12-11/no-kick-boards/IMAGE-COMPARE.md`. By build and image comparison only: on the G3507 the change added 1.5 kB, all in the ADC start, poll and interrupt paths and the PWM channel setup; on the L1306 and C1104, 168 bytes in the ADC poll path; on the MSPM33 no function changed, and 8 more bytes of RAM moved 22 address constants. That note gives the self-test command for each board. Three runs each would prove it; none was run.

