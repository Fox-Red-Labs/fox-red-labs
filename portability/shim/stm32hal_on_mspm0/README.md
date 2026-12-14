# Will my STM32 HAL code build and run on an LP-MSPM0G5187?

Short answer: 700 of 793 real ST-HAL source files compile unchanged against this layer, up from 103 before (two runs, the same 700 files). "Compile unchanged" means no compiler error, a body for every `HAL_`, `LL_` or `BSP_` function the file calls, and no edited line. It does not mean the code behaves. Of the 700, 28 call at least one function whose body only returns `HAL_ERROR` (the DAC on a chip without one, I2C target mode, a timer one-pulse call, a peripheral the chip lacks) and 164 more call only functions that do nothing (`LL_EXTI_SetEXTISource`, `HAL_SYSCFG_StrobeDBattpinsConfig`); 508 call neither (how counted). On the LP-MSPM0G5187 the self-test prints 26 PASS lines and 1 SKIP, no FAIL, in the first complete boot of each of 3 logs, and nine of ST's own example programs ran. Every other file was compiled and linked, not run. Nothing added on 2026-12-08 for the clock, registers, LPTIM, the MPU, the absent modules or the middleware has run on a board: it builds only.

Terms: [vocab](../../../docs/vocab.md). "Accepted with no effect" means the name and its fields compile and the call returns success, but the chip does nothing for it. The layer answers ST's calls with TI MSPM0 DriverLib. File counts: 2026-12-08, host build only. Board runs: 2026-12-07 and 2026-12-08 on one LP-MSPM0G5187. MSPM0 SDK 2.11.00.07 and TI Arm Clang 5.1.1.LTS; the SysConfig version was not recorded. LP-MSPM0G3507: builds; last self-test 2026-11-13, 16 PASS, 0 FAIL, 1 SKIP in the first complete boot of `logs/selftest-final.log` (before the calls added since).

Sub-pages: RUNS.md (every board run and its log), LOGS-AND-QUESTIONS.md (how to read the logs), QUESTIONS.md, CLOCKS.md, REGISTERS.md, ABSENT-MODULES.md, PERIPHERALS-mspm0g5187.md (pins, flags, I2C, SPI, ADC, DAC), REGENERATE.md, coverage/FAMILIES.md (the same corpus on every TI family), [../st_middleware/](../st_middleware/README.md).

## The number

| Run | Compile unchanged | Report |
|---|---|---|
| Before (layer as first committed) | 103 of 793 | |
| 2026-12-07 | 632 | |
| Registers, LPTIM, absent-module names, other families' names (alone) | 696 | |
| Everything merged, 2026-12-08 | **700** | |

By suite: ST examples for the NUCLEO-G071RB 358 of 365, for the NUCLEO-F411RE 145 of 152, third-party libraries 197 of 276; `main.c` files alone 211 of 217. Of the 93 that fail, 14 are ST examples: the 4 RTC time-base files, the 2 timer-DMA and 4 SPI-as-USART `main.c` files that write registers the chip has no counterpart for (`SPI->DR`, `TIM->CCR3`, `RTC->CR`), and 4 `_it.c` files that wait on those. The other 79 are in third-party libraries; for 65 of them the compiler names no ST symbol (a project's own CubeMX pin and handle names, a library's own types, FreeRTOS configuration). The ranked list: final-2026-12-08. The same corpus on other TI chips (compile and link, 1 run each): LP-MSPM0G3507, G3519 and L2228 700, LP-MSPM0G5187 and MSPM33C321A 694 (six I2C `_it.c` files, see Registers); the rest are in coverage/FAMILIES.md.

**LP-MSPM0G3519.** `BOARD=mspm0g3519` builds with `boards/mspm0g3519/selftest.syscfg`. The self-test, the clock test (64 MHz through the SYSPLL), ST's flash, CRC, SPI, timer and RTC examples and an ST-style bootloader ran on it: PERIPHERALS-mspm0g3519.md has the pins and results, FLASH-AND-BOOT.md the flash page mapping, the bootloader and `fr_jump_to_bsl()`.

**LP-MSPM33C321A (Cortex-M33).** `BOARD=mspm33c321a` builds with `boards/mspm33c321a/selftest.syscfg` through `build_mspm33.sh`; the chip's body is `stm32_hal_mspm33.inc`. The self-test, the clock test (ST's 64 MHz request through the PLL, measured), the M33 feature test (MPU regions, nested interrupts with ST's priority grouping, TrustZone state, FPU), 11 of ST's own examples with no line changed and the crypto calls (AES-GCM, random numbers, hashes) ran on it, 3 of 3 logs each: PERIPHERALS-mspm33c321a.md has the mapping and what an M4 program assumes that differs, CRYPTO-mspm33c321a.md the crypto calls. I2C, SPI, ADC, flash and the independent watchdog are not mapped yet and return `HAL_ERROR`. Against the 793 corpus files this chip's layer compiles and links 631 and 429 of those call no function that returns `HAL_ERROR` or does nothing (compile and link only, the run).

## Use it

1. Keep ST's source files, `main.h` and the `*_msp.c` and `*_it.c` files. `SystemClock_Config`, the Msp functions and the ST interrupt handlers compile; the clock calls move the chip's clock (CLOCKS.md; builds only until a board runs them), the Msp functions run inside each peripheral's `Init`, and the `*_IRQHandler` names are never called (the layer's own vectors call the HAL callbacks).
2. A SysConfig file for the chip (`test/selftest.syscfg`, `boards/mspm0g5187/selftest.syscfg`) sets the clock the chip boots with, 32 MHz. Call `SYSCFG_DL_init();` before `HAL_Init();`.
3. `OUT=$PWD/out BOARD=mspm0g5187 portability/shim/stm32hal_on_mspm0/build.sh <name> <file.syscfg> <your .c files> -I<your Inc> -DUSE_HAL_DRIVER`. Options, all off unless you add them: `-DFR_TRACE_BSP` (each `BSP_LED_*` call prints a line), `-DFR_PB_SCRIPT` (no button is wired, so this presses one for 500 ms in every 3000 ms), and the SPI, I2C and ADC options in PERIPHERALS-mspm0g5187.md.
4. Back the board up (`python3 tools/frl/frl.py backup --board mspm0g5187 --probe <serial>`), then flash and watch the console: `BOARD=mspm0g5187 ./run.sh <image.out> <log> [seconds]`. Set `PROBE` (as `python3 tools/frl/frl.py detect` prints it) and `CONSOLE`; the script stops without them. `NOVERIFY=1` flashes without the read-back (a program that prints once at boot is cut by the verify) and also needs `DSLITE` to point at UniFlash's `dslite.sh`.

### How to test a change

After any change to a shared layer file, build every target, then kick the tires on a board. Method: docs/methodology.md section 15.

1. `./check_all_builds.sh` builds each target's self-test and, for the G5187, G3519 and L2228, the busy-system and robustness images (about 3 minutes, no board). It also checks that no two features claim the same pin or DMA channel (`check_claims.py`; the shared claims we accept are in `claims_known.txt` with the reason).
2. `python3 tools/frl/frl.py backup --board <board> --probe <serial>`, then `./kick.sh <board>` (mspm0g3519, mspm0g5187 or mspm0l2228). It runs the self-test, `test/system_busy.c` (UART, SPI, ADC, PWM, a timer interrupt and I2C at the same time, with one ST clock change in the middle) and `test/kick_tires.c` (wrong arguments, boundaries, repeat loops, interrupts inside blocking calls). One PASS or FAIL line per stage, with seconds. About 3 minutes on a G board.
3. When the busy image fails, `examples/run_busy.sh <board>` has already re-run it with each failing feature alone and with each other feature switched off, through the debugger and without a reflash, and printed which combination fails.

## What runs and what only builds

The [call table](../../../docs/porting/stm32-hal.md) tags each row "works" (a run checked it), "builds only" or "no equivalent". On the LP-MSPM0G5187:

| Check | Result | Log |
|---|---|---|
| Self-test: GPIO, EXTI, tick, UART (blocking, interrupt, DMA), SPI internal loopback, I2C no-acknowledge, ADC (pin map, temperature, refused channels, two ranks), timers, flash, CRC, RTC, DWT, DMA memory to memory, LL GPIO, IWDG | 26 PASS lines, 0 FAIL, 1 SKIP in the first complete boot of each of 3 logs. The skip is the PWM pin level (needs a wire from PA26 to a GPIO input). | `logs/mspm0g5187/selftest_adc-run1.log` to `-run3.log` |
| ST `UART_Printf` (STM32CubeF4), `printf` through ST's `__io_putchar`, 9600 baud, 8 bits, odd parity | ST's message line appears once, in 3 of 3 logs. That is the whole check. | `st_uart_printf-run1.log` to `-run3.log` |
| ST `TIM_TimeBase` (STM32CubeG0), TIM2 update interrupt toggles the LED | 14 toggles, mean interval 0.994 to 0.995 s; shortest 0.890 s, longest 1.099 s | `st_tim_timebase-run1.log` to `-run3.log` |
| ST `HAL_TimeBase_TIM` (STM32CubeF4), the program's own `HAL_InitTick` makes TIM5 the 1 ms tick | 14 toggles, mean 0.997 s; shortest 0.982 s, longest 1.012 s | `st_hal_timebase_tim-run1.log` to `-run3.log` |
| ST `SPI_FullDuplex_ComPolling_Master`, `I2C_TwoBoards_ComPolling` (master, nothing at its address) and `ADC_SingleConversion_TriggerSW_IT` (STM32CubeG0), 0 lines changed | SPI compare passes through the internal loopback; every I2C transmit returns `HAL_ERROR` with error 20569 (no acknowledge), 819 to 820 in 4.7 s, no data transferred; 9 conversions per log on a floating pin. 3 of 3 logs each. | `st_spi_polling_master-run1.log`, `st_i2c_polling_master-run1.log`, `st_adc_singleconv_it-run1.log`, each to `-run3.log` |
| Self-test T27 to T34 (ADC watchdog, timer-trigger DMA, continuous DMA) | 35 PASS, 0 FAIL, 1 SKIP in the first complete boot of 1 log; timer DMA 62 and 125 callbacks in 2001 ms at 1 kHz and 2 kHz (62 and 125 expected) | `selftest_adc3-run1.log` |
| ST `ADC_AnalogWatchdog`, `ADC_SingleConversion_TriggerTimer_DMA` and LL `ADC_SingleConversion_TriggerSW_Init` (STM32CubeG0), 0 lines changed | each ran in 1 log: the watchdog callback fired after each of 5 presses with the pin held by a pull; the timer example completes its buffer every 160 ms; the LL example converts once per press (6) | `st_adc_awd_up-run1.log`, `st_adc_awd_down-run1.log`, `st_adc_timer_dma-run1.log`, `ll_adc_sw-dev1.log` |
| LP-MSPM0L2228: low power, RTC, tamper, backup registers, LCD memory; ST's PWR_SLEEP, PWR_LPSLEEP, PWR_STANDBY, RTC_Alarm, RTC_Calendar, RTC_TimeStamp unchanged | 12 PASS and 6 PASS in 3 logs each; the six examples ran 3 logs each; the date and BKP_DR0 to DR6 survive resets. Details: LOW-POWER.md, PERIPHERALS-mspm0l2228.md, METERING.md | `logs/mspm0l2228/` |
| Other ST ADC examples; `HAL_DAC_*` on the comparator's DAC | builds only. The DAC's pad voltage was never measured; self-test rows T35 and T36 are built, not run. | none |

Details, controls and values: PERIPHERALS-mspm0g5187.md.

How to read the logs: LOGS-AND-QUESTIONS.md.

Builds only: the clock calls, the register access, LPTIM, the MPU, the DAC, and the Ethernet, USB and other absent-module names.

## What differs

- **Timer or baud values:** the chip boots at SysConfig's 32 MHz. ST's RCC and LL_RCC calls move the clock to the one the program asks for if the chip can make it (64 MHz on an MSPM0G), else the nearest below, and the program is told the clock its own arithmetic gave. The PWR and flash-latency calls are accepted with no effect. CLOCKS.md.
- ST's 17 timer names share the chip's four timers: TIMG0, TIMG6, TIMG7 and TIMA0 (`tim_idx` in `stm32_hal_mspm0.c`). TIM2 and TIM5 are TIMG6, TIM6 is TIMG0, TIM1 and TIM3 are TIMG7, so two ST timers that map to one chip timer cannot both be used. The chip's timers count down; `__HAL_TIM_GET_COUNTER` returns the up-counting equivalent.
- USART1 and USART2 are the LaunchPad kit's backchannel UART (PA10 TX, PA11 RX). The other USARTs map to a UART whose pins are not routed, and `HAL_UART_Init` returns `HAL_ERROR`. That is the build without a pin map; with one (`-DFR_ST_PINMAP`), each UART, I2C and SPI instance of the CubeMX file has its own UNICOMM block (see PERIPHERALS-mspm0g5187.md). The UART receive FIFO holds 4 bytes: arm `HAL_UART_Receive_IT` before the sender starts.
- I2C and SPI: ST's `I2C1` to `I2C4` are the UNICOMM block UC1 (J1 pins 9 and 10) and ST's `SPI1` to `SPI4` are UC3 (header J20), controller mode only. Not run: a transfer to an I2C device that answers, and the SPI pads. Pins and checks: PERIPHERALS-mspm0g5187.md. On the LP-MSPM0G3507, I2C1 is PB2 and PB3, SPI1 is PB9, PB8 and PB7, and ADC channels 0 to 3 are PA27 to PA24.
- ADC and DAC: ST channels 0 to 11 are header pins and `ADC_CHANNEL_TEMPSENSOR` is chip channel 29 (table); channels 12 and up return `HAL_ERROR`. The analog watchdog, a timer trigger, one-rank DMA, 12, 10 and 8-bit results and 32 LL ADC calls are there; ST's `HAL_DAC_*` drive the 8-bit DAC inside the comparator COMP0 on PA11 (J4 pin 33), builds only. What each does and where it stops: PERIPHERALS-mspm0g5187.md.
- **Timer encoder mode and injected ADC conversions** (`stm32_hal_enc.inc`, `stm32_hal_inj.inc`; builds only, no board run yet: `test/enc_check.c` with `examples/run_enc.sh`, `test/inj_check.c` with `examples/run_inj.sh`, expectation `port/EXPECTATION-encoder-injected-2026-12-11.txt`). Both are built into a program only when it calls one of the names, so every other image is unchanged. `HAL_TIM_Encoder_*` counts with the chip's quadrature block on TIMG8 to TIMG11 (LP-MSPM0G3507, LP-MSPM0G3519, LP-MSPM0L2228); the LP-MSPM0G5187 has no such timer and `HAL_TIM_Encoder_Init` returns `HAL_ERROR` there. `HAL_ADCEx_Injected*` runs a group of up to four ranks on the top conversion memories, started by software or by a timer event; the LP-MSPM0G5187 and the MSPM33 return `HAL_ERROR`. What each setting does and where each call stops: REGISTERS.md. The calibration-based ADC macros (`__HAL_ADC_CALC_TEMPERATURE`, `__HAL_ADC_CALC_VREFANALOG_VOLTAGE`, `VREFINT_CAL_ADDR`) are not added: the chip has no factory calibration words for them.
- **VREFBUF and the MSI PLL mode** (`stm32_hal_vrefbuf.inc` for VREFBUF, built when the program calls it; `stm32_hal_extra.c` for the MSI calls; builds only, no board run yet: `test/vrefbuf_check.c`, `examples/run_vrefbuf.sh`, expectation `port/EXPECTATION-equivalents-2026-12-11.txt`). ST's VREFBUF makes a buffered reference that the ADC and DAC read against. On the STM32G4 scale 1 is 2.5 V, which the MSPM0 VREF block makes too (`DL_VREF_*`, in the SDK header of all six boards), so `HAL_SYSCFG_EnableVREFBUF` turns the block on at 2.5 V and every ADC conversion reads it (one reference constant in `HAL_ADC_ConfigChannel`, so single, sequence, DMA, timer-triggered and injected conversions all follow; conversion memories already configured are rewritten at once). `HAL_SYSCFG_DisableVREFBUF` switches the block off and the ADC returns to VDDA. On the LP-MSPM0G3507 and LP-MSPM0G3519 the DAC reads the VREF+ pad while the block is on (the DAC cannot select the internal reference itself; the block drives that pad). `HAL_SYSCFG_VREFBUF_HighImpedanceConfig(SYSCFG_VREFBUF_HIGH_IMPEDANCE_ENABLE)` means an outside reference on VREF+: the internal one goes off and the ADC reads the pad (VREF- must be on ground); `_DISABLE` returns to the internal one. On the C1104, which has no VREF+ pad, a constant ENABLE stops at the compiler. ST's 2.048 V (scale 0) and 2.9 V (scale 2) return `HAL_ERROR` and the ADC stays on VDDA: the chip makes 1.4 V and 2.5 V only, and rescaling counts in software would be wrong on every path that hands raw counts to the program (the G5187's hardware DMA, a direct read of the result register), while 2.9 V would clip every input above 2.5 V. The scale table is known for the STM32G4 only (the chip define says which family the source is); any other family returns `HAL_ERROR` from the enable, with no guess. `HAL_SYSCFG_VREFBUF_TrimmingConfig` does nothing (the chip's reference is trimmed at the factory). The VREF+ pad needs its decoupling capacitor while the internal reference is on (the LP-MSPM0G3507 and LP-MSPM0G3519 carry one; SysConfig's note for the block says an external capacitor is required). A program that does not call these names builds as before (the code is built only when `build.sh` sees the call). `HAL_RCCEx_EnableMSIPLLMode` and `HAL_RCCEx_DisableMSIPLLMode` do nothing: ST locks the MSI to the 32.768 kHz crystal, the SYSOSC has no lock to a crystal (its frequency correction loop uses a resistor, which not every board has), and the layer already runs the nearest SYSOSC clock whatever MSI range was asked (CLOCKS.md), so only the clock's accuracy differs.
- The RTC is a calendar counted from the tick, in RAM: it restarts at 2000-01-01 at every reset (LP-MSPM0G3507 and LP-MSPM0G5187). On the LP-MSPM0L2228 it is the chip's own RTC_A in the battery-backed domain and the date survives resets (LOW-POWER.md). `DWT->CYCCNT` is computed from SysTick.
- `BSP_LED_*` drives the LaunchPad kit's one LED for every ST LED name (PA0, or PA17 on the LP-MSPM0G5187). No button is wired to PB13, so `BSP_PB_*` reads not pressed unless you build with `-DFR_PB_SCRIPT` (details and the LL form: PERIPHERALS-mspm0g5187.md).

## Registers

`USART2->ISR`, `->ICR`, `->RDR`, `->TDR` and `hi2c1.Instance->ISR`, `->ICR`, `->RXDR`, `->TXDR` reach the chip's own registers, and ST's flag names carry the chip's bit values. A field with no counterpart (`USART2->CR1`, `SPI1->DR`, `TIM2->CCR1`, `I2C->TIMINGR`) is a compile error whose message says why. The I2C register map covers the LP-MSPM0G3507's I2C block; on the LP-MSPM0G5187's UNICOMM block `hi2c->Instance->ISR` still stops the compiler (6 ST example files). Tables: REGISTERS.md. Builds only.

## Where two pieces overlap

Two parts of the layer were written twice, by different sessions. Each target uses one.

| Part | LP-MSPM0L1306, LP-MSPM0C1104 | LP-MSPM0G3507, G3519, G5187 | LP-MSPM0L2228 | LP-MSPM33C321A |
|---|---|---|---|---|
| LPTIM | `stm32_hal_lptim.h` and `.inc`: a pulse counter on TIMG1 (L1306) or TIMG8 (C1104), run on both boards | `stm32_hal_more.c`: TIMG8 on the 32.768 kHz clock, builds only | calls return `HAL_ERROR`: TIMG8 is ST's TIM2 and TIM5 here | `stm32_hal_more.c` stand-ins (no TIMG8) |
| MPU | not built | `stm32_hal_cortex.c`, the ARMv6-M MPU, builds only | same | `stm32_hal_mpu_mspm33.inc`, ARMv8-M, 15 of 15 checks on the board; `stm32_hal_cortex.c` leaves its MPU part out |
| Absent-module names (`stm32_hal_absent.h`) | not included | all modules | all except the LCD, which `stm32_hal_lcd_l2228.h` implements | all except crypto, RNG and hash, which `stm32_hal_cryp_mspm33.h` implements |

## Traps for ported code

| If you see | Cause | Do this |
|---|---|---|
| A call with a NULL buffer or length 0 returns `HAL_OK` or `HAL_TIMEOUT` (`HAL_UART_Transmit(NULL)` sent what sits at address 0); an Init call with a NULL handle returns `HAL_OK` | The layer did not check its arguments; ST returns `HAL_ERROR` | Fixed 2026-12-09 in the UART, SPI, I2C memory, ADC Init and DeInit calls; rows K1 and K2 of `test/kick_tires.c` fail without the fix |
| A program waits for `HAL_SPI_STATE_READY` or `HAL_I2C_STATE_READY` after Init and never gets it (G3507, G3519, L2228) | Init left the state at RESET; only the `_IT` and `_DMA` calls set READY | Fixed 2026-12-09; row K8 |
| `HAL_I2C_Master_*` with `HAL_MAX_DELAY` never returns on the LP-MSPM0L2228 | The pads give no no-acknowledge on an empty bus (cause not found, `mspm0l2228/FAQ.md`), so the call waits for its timeout, and a timeout that never ends never ends | Give every I2C call there a finite timeout; row K6b of `test/kick_tires.c` skips the unbounded call on that board |
| A timer started before `SystemClock_Config` runs faster or slower after it | Its register numbers stay, as on ST: the rate follows the ratio of the clocks the program believes in | Start the timer after the clock call. The busy image counts to that ratio (rows B3 and B5) |
| The program hangs in `HAL_Delay`, the tick never counts, and the debugger shows the core in `Default_Handler` (ICSR VECTACTIVE 15) | The layer's `SysTick_Handler` and the SDK startup file's are both weak, so the link order decides which one the vector table gets. With 10 or more objects the shell's `o*.o` sorted the startup file (`o10.o` and up) before `o2.o` | `build.sh` links the objects in build order, the layer first. The rule: the layer's `SysTick_Handler` is weak, ST's `stm32xx_it.c` one is strong and always wins, and the startup file's must lose. `HAL_InitTick` now returns `HAL_ERROR` (so `HAL_Init` does too) when the vector is the startup default, instead of hanging. Every other vector the layer owns is a strong definition |
| Code that keeps time through `mktime` is hours off (5 hours on the LP-MSPM0G5187) | TI's C library applies its default time zone, US Central with the daylight flag, in `mktime` | Define `__mktime64` as UTC in the program: `ports/dlms-cosem-st/board/utc_mktime.c` is a working one. A meter, a logger or any ported time code needs it (`mspm0g5187/FAQ.md`) |
| ST's `IWDG_Reset` (LSI measured with a timer capture) stalls after start | No MSPM0 timer can capture LFCLK edges | `HAL_TIMEx_TISelection(TIM_TIM16_TI1_LSI)` plus `HAL_TIM_IC_Start_IT` now counts LFCLK against SYSOSC with the frequency counter and hands the callback two capture values; the callbacks run inside `HAL_TIM_IC_Start_IT` |
| `HAL_FLASHEx_Erase`, `HAL_FLASH_Program` or `fr_app_valid` returns an error (error 5 from `HAL_FLASH_GetError`) for an address that is not main flash | Each target refuses what is outside its physical flash and SRAM (`FR_FLASH_CHIP_END`, `FR_SRAM_END` in `stm32_hal_mspm0.h`: G3507 and G5187 128 kB, G3519 512 kB, L2228 256 kB, L1306 64 kB, C1104 16 kB, MSPM33 1 MB) | Use `FLASH_BASE`, `FLASH_SIZE` and `FLASH_PAGE_SIZE`, not ST's 0x08000000 addresses |
| A call of `strnlen`, `strlcpy` or `strtok_r` fails at the link in C (`unresolved symbols`) and is an error in C++; `strcasecmp` and `strncasecmp` are an error in C++ only | TI's C library has no `strnlen` (only `strnlen_s`, which `<string.h>` maps from `strnlen` only under `__STDC_WANT_LIB_EXT1__`), `strlcpy` or `strtok_r`, and declares `strcasecmp` and `strncasecmp` only in `<strings.h>`, whose inline `index` does not compile as C++ | Since 2026-12-11 `stm32_hal_compat.h` declares all five and `stm32_hal_extra.c` has weak bodies for the first three, so a project's own definition wins and an unused body is not in the image. `itoa`, `utoa`, `strsep`, `strndup` and the like stay missing: a project often defines its own with another signature, so a declaration here could break a build that works. Host test: `test/libc_gap_host.sh` |
| A SPI or I2C block on the LP-MSPM0G5187 reads all zero registers after ST's 64 MHz set-up | The block's mode write inside `DL_SPI_enablePower` is lost when the CPU runs above 32 MHz | Fixed in the layer (`fr_uc_mode`); in your own DriverLib code set the mode again after the power-up delay and read it back |

## Not for this chip

The types, names and constants of USB, Ethernet, FMC, QSPI, SDMMC, SAI, LTDC, DMA2D, DCMI, the crypto blocks, FDCAN, I2S, IrDA, SmartCard and the comparators exist so the program compiles; their calls return `HAL_ERROR` or 0 (ABSENT-MODULES.md). LPTIM runs on a general-purpose timer clocked from the 32.768 kHz clock, internal clock only. The Cortex MPU calls (`stm32_hal_cortex.c`) write the chip's MPU. FreeRTOS, FatFs and lwIP are not ST HAL: the middleware ST projects bring is in [../st_middleware/](../st_middleware/README.md). LL code that uses LL calls compiles; the LL ADC calls are real functions on the LP-MSPM0G5187 only, and generated stubs elsewhere.

## What is left

93 of 793 files do not compile unchanged (above). A default `main.h` for the CubeMX project names was refused: a pin on this chip is not a pin on ST's board, so any value would be invented. The register rows that stay dead and why: REGISTERS.md. How to regenerate the name, type and LL headers: REGENERATE.md.

## The two smallest boards

The layer also builds for the LP-MSPM0L1306 (4 kB of RAM) and the LP-MSPM0C1104 (1 kB of RAM): `BOARD=mspm0l1306` or `BOARD=mspm0c1104` in `build.sh`, with `boards/<board>/selftest.syscfg`. A trimmed self-test passed in 3 of 3 logs on each (14 and 12 PASS lines, 0 FAIL), ST's `UART_Printf`, `TIM_TimeBase`, `LPTIM_PulseCounter` and `GPIO_IOToggle` ran unchanged in 3 of 3 logs on each, and a sleeping pulse counter fed through the event fabric counted correctly on the L1306. Pins, what is missing and the traps: PERIPHERALS-mspm0l1306.md and PERIPHERALS-mspm0c1104.md. What the layer costs in flash and RAM, and how it was cut: SIZES.md.

## Questions

Questions on the I2C, SPI and ADC calls (temperature channel, the DAC, a floating watchdog pin, I2C on an empty bus) are in PERIPHERALS-mspm0g5187.md. Questions on UART DMA, PWM, flash erase, the watchdog and the tick are in LOGS-AND-QUESTIONS.md.

### Why does the RTC date restart?

On the LP-MSPM0G3507 and LP-MSPM0G5187 the RTC is a calendar counted from the tick, in RAM, from 2000-01-01 00:00:00 (`stm32_hal_compat.c`), so every reset starts there. It drifts with the CPU clock; the size of the drift is not measured. The LP-MSPM0L2228 has a real RTC with a crystal and a battery-backed domain: there the date survives resets, see LOW-POWER.md.

### How big is it?

Flash, text plus data, from the linker: `UART_Printf` 10.5 kB, `TIM_TimeBase` 11.9 kB, `HAL_TimeBase_TIM` 12.0 kB (the two timer examples with `-DFR_TRACE_BSP`). RAM, data plus bss, stack not included: 3.3, 3.4 and 3.4 kB. The SPI, I2C and ADC examples are in PERIPHERALS-mspm0g5187.md. Source: `coverage/RESULTS-ROWS-2026-12-07.csv` and `RESULTS-ROWS-2026-12-08.csv`. 1 kB is 1,024 bytes.

### Why are my timer periods coarse for a large prescaler?

The chip's prescaler is 8 bits times a divider up to 8, so 2048 at most; ST's goes to 65536. The layer folds the excess into the period (`tim_clock` in `stm32_hal_mspm0.c`): the same total count in coarser steps. PWM refuses a prescaler above 2048. The self-test's 100 ms timer (ST's prescaler 3199, period 999) gave 10 callbacks in 1050 ms.

### How do I regenerate the name, type and LL headers?

See REGENERATE.md.

### Why does the program say 64 MHz when the chip runs 32?

ST's `SystemClock_Config` asked for 64 MHz and an MSPM0L tops out at 32 MHz. The layer runs the nearest clock below the request, returns `HAL_OK`, and keeps ST's number for `SystemCoreClock` and `HAL_RCC_GetHCLKFreq` so the program's own arithmetic stays consistent; baud, tick, I2C, SPI and timer values are converted. The real clock is `fr_clk.mclk` (CPU) and `fr_clk.ulp` (UART, I2C, SPI). `-DFR_CLK_POLICY=1` tells the program the real clock instead and uses ST's register numbers as they are. Builds only.

### Why does a loop that waits by counting run slow after SystemClock_Config?

A software delay counted for 64 MHz runs at the real CPU clock, 32 MHz on an MSPM0L. Only calls that take a time (`HAL_Delay`, `HAL_SYSTICK_Config`, `LL_mDelay`, timers, baud, I2C and SPI settings) are converted; a loop count and a direct write to `SysTick->LOAD` are not. Use `HAL_Delay`.

### How do I change the clock at run time?

Call ST's `HAL_RCC_OscConfig` and `HAL_RCC_ClockConfig` again (or the LL calls ending in `LL_RCC_SetSysClkSource`). Each switch goes through the 32 MHz oscillator, with the ULPCLK divider and flash wait states set before the clock rises, and re-derives every open UART, I2C, SPI and timer. A byte on a UART finishes first; a SPI or I2C transfer in progress is not protected. Builds only.

### Why does `RCC->CR` or `RCC->BDCR` read what my program set?

The layer keeps a RAM copy of `CR`, `CFGR`, `BDCR` and `CSR` that its clock calls update. Writes to `RCC->` do nothing; use the HAL or LL calls.
