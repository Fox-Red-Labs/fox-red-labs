# Will my STM32 HAL code build and run on an LP-EM-CC2755P10?

Short answer: mostly, to build; less so to behave. 631 of 793 real ST-HAL source files compile and link unchanged against this layer, up from 66 with ST's names alone, and 412 of those 631 call no function that returns `HAL_ERROR` or does nothing. "Unchanged" means no compiler error, a body for every `HAL_`, `LL_` or `BSP_` (ST's board support) call, and no edited line; it does not mean the code behaves, because many bodies accept a call with no effect. On the board, 22 of 23 self-test rows pass and four of ST's own examples pass their checks (details under Results). The file counts come from before the 2026-12-08 fixes and the header regeneration; the coverage run was not repeated.

Terms: [vocab](../../../docs/vocab.md). The layer answers ST's calls with TI Drivers on FreeRTOS, from the generated name and type headers of the MSPM0 layer (included by path). Checked 2026-12-08 on one LP-EM-CC2755P10 on an LP-XDS110 probe; SimpleLink Low Power F3 SDK 9.21.00.36 LTS, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0 (TI's pin and driver configuration tool); board checks built against the MSPM0 layer as committed at e4f3f3180.

## Results

| Check | Result | Log |
|---|---|---|
| ST corpus (793 files), LP-EM-CC2755P10 | 631 compile and link, two runs agree; 412 of those call nothing that returns `HAL_ERROR` or does nothing. Before: 66 and 66. | |
| Same, LP-EM-CC2340R5 | 630. Builds only: no CC2340R5 was used. | same folder |
| Self-test, no wire (`test/selftest.c`), after the fixes | 22 PASS, 1 FAIL per log, in each of 3 logs. The fail is T11, temperature: the driver says 10 to 12 C, the raw sensor 16.25 to 18.00 C, in a room of about 21.7 C (house sensors); the window stays 15 to 45 C. The offset sits in the sensor or in TI's correction polynomial, not in this layer's conversion; no calibrated reference was at the bench ([FAQ](../../../cc2755p10/FAQ.md)). The new rows T21 (flash guard), T22 (DMA guard), T23 (delay) and T24 (WWDG arguments) pass; T21 and T22 fail on the layer before the fixes (`selftest-oldlayer-run1.log`, 1 log). The watchdog reset (T20) passes in all 3. | `logs/cc2755p10/selftest-postfix-run1.log` to `-run3.log` |
| ST `GPIO_IOToggle`, `-DFR_TRACE_GPIO`, after the fixes | Pin level read back from the pad alternates on every toggle; 104.0 ms per toggle. | `st_gpio_iotoggle-postfix-run1.log` to `-run3.log` |
| ST `TIM_TimeBase`, after the fixes | 16 or 17 toggles, mean 1.000 to 1.007 s by the host clock (the program's own tick prints are exactly 1000 ms apart; the spread is the Mac's serial timing under load). | `st_tim_timebase-postfix-run1.log` to `-run3.log` |
| ST `CRC_Example` (`stm32g0xx_hal_msp.c` left out), after the fixes | ST's CRC compare passes, LED on, no toggle after it. | `st_crc_example-postfix-run1.log` to `-run3.log` |
| ST `UART_Printf` (F4), 9600 baud, odd parity, after the fixes | ST's message line once per boot, 2 boots in each log (the flash tool resets the chip once); `check_st.py` now counts boots. | `st_uart_printf-postfix-run1.log` to `-run3.log` |

The expectations, written first, are in `EXPECTATION-cc2755p10-2026-12-08.txt` (first runs), `EXPECTATION-tempdiag-2026-12-08.txt` and `EXPECTATION-fixes-cc2755p10-2026-12-08.txt` (after the fixes). The runs before the fixes are still in `logs/cc2755p10/` under their old names. Ignore `selftest-postfix1-run1.log` to `-run3.log`: they come from a build with a bug since fixed.

## Use it

1. Keep ST's source files, `main.h` and the `*_msp.c` and `*_it.c` files; leave out `system_stm32*.c` and the start-up file. The build renames the `*_it.c` handlers `SysTick_Handler`, `PendSV_Handler` and `SVC_Handler` (FreeRTOS owns them).
2. `boards/cc2755p10/st.syscfg` sets the TI Drivers instances; `gen_instances.py` turns its output into the table that says which instance each ST name is.
3. `OUT=<folder> BOARD=cc2755p10 build.sh <name> <file.syscfg> <your .c files> -I<your Inc> -DUSE_HAL_DRIVER`. The program's `main` runs in the SDK's FreeRTOS main thread. Set `MSPM0` to a copy of the MSPM0 layer folder to pin its revision.
4. Back the board up (`python3 tools/frl/frl.py backup --board cc2755p10 --probe <serial>`), then `PROBE=<serial> CONSOLE=<port> ./run.sh <image.out> <log> [seconds]` (it exits with `frl flash`'s status and scrubs the home folder from the `.flash` log). Options, off unless added: `-DFR_TRACE_BSP`, `-DFR_TRACE_GPIO`, `-DFR_SPI_INTERNAL_LOOPBACK`, `-DFR_UART_KEEP_RX`.

## What differs

- **Tick.** `HAL_GetTick` and `HAL_Delay` run on the 1 ms FreeRTOS tick; `HAL_Delay` sleeps the task, so the idle task can enter standby (2 or 3 entries in an idle 1000 ms delay).
- **Pins.** GPIOA pin n is DIO n, GPIOB pin n is DIO 16+n; PA5 is the green LED, PC13 or PB13 the button. Alternate-function modes are accepted with no effect. Full table: PERIPHERALS-cc2755p10.md.
- **Stop.** `HAL_PWR_EnterSTOPMode` and its siblings wait for an interrupt; the Power driver does the standby. To hold the chip asleep, block on an RTOS object or `HAL_Delay`. The UART receiver is on only while a receive is pending, because an enabled one blocks standby.
- **Flash** ([FAQ](../../../cc2755p10/FAQ.md#st-hal-code-on-this-board)). `HAL_FLASH_*` works on a 16 kB region of non-volatile storage (NVS); ST's 0x08000000 addresses wrap into it, others return `HAL_ERROR`. The flash is locked until `HAL_FLASH_Unlock`, and `HAL_FLASH_Lock` locks it again (program and erase return `HAL_ERROR` while locked). A page erase must be of type `FLASH_TYPEERASE_PAGES`, with `NbPages` of 1 or more, and its pages must fit in the region without running past its end; anything else returns `HAL_ERROR` before a sector is touched (it used to erase sector 0 and return `HAL_OK`).
- **DMA** ([FAQ](../../../cc2755p10/FAQ.md#st-hal-code-on-this-board)). `HAL_DMA_Start` is a CPU copy and does one thing: memory to memory, both addresses incrementing, normal mode, the same unit size on both sides, addresses aligned to it. Any other request (peripheral direction, fixed address, circular, mixed sizes) returns `HAL_ERROR` with ErrorCode 0x100 and moves nothing. The TI Drivers move their own peripheral data with their own DMA.
- **Blocking calls.** I2C blocking calls use ST's timeout (`I2C_transferTimeout`); `HAL_MAX_DELAY` waits for ever, as ST's does. A blocking UART transmit or receive returns `HAL_ERROR` when the driver reports an error (framing, cancel), `HAL_TIMEOUT` when the timeout runs out. In an interrupt or the FreeRTOS timer task `HAL_MAX_DELAY` is cut to 2 s there. The `_IT` and `_DMA` I2C forms finish inside the call (bounded at 1 s). `HAL_I2C_IsDeviceReady` probes with a one byte read (the driver refuses an empty transaction), so a target with a read pointer sees one read.
- **Busy flags.** One UART transmit, one UART receive and one SPI transfer at a time per instance; the flag is taken in a critical section, so two tasks cannot both start. Init, deinit and `HAL_UART_DeInit` clear the flag, because closing the driver cancels the transfer. `HAL_UART_DeInit` now closes UART2 (the shared one only aborted).
- **Timers.** The time base runs on ClockP (the TI Drivers clock module) ticks of 10 us, not whole milliseconds; `__HAL_TIM_GET_FLAG(TIM_FLAG_UPDATE)` and `__HAL_TIM_CLEAR_FLAG` work for polling loops; `__HAL_TIM_SET_AUTORELOAD` and `SET_PRESCALER` restart a running timer with the new period.
- **ADC.** Conversions are 12 bit; `Init.Resolution` of 10 or 8 bits shifts the value down to that width, 6 bits or any other value returns `HAL_ERROR` from `HAL_ADC_Init`.
- **WWDG** ([FAQ](../../../cc2755p10/FAQ.md#st-hal-code-on-this-board)). The prescaler is decoded as ST encodes it (exponent in bits 9:7); an invalid one, or a window below the counter (closed window, not built), returns `HAL_ERROR` before the watchdog starts (it cannot be stopped).

## Checks that run without a board

`bash test/run_host_checks.sh` (about 2 s): the pure checks in `tidrv_checks.h` (flash range, DMA shape, WWDG prescaler, delay chunks) and the boot counting of `examples/check_st.py`, then `check_header_fresh.sh`, which fails when `stm32_hal_tidrivers.h` is not what `gen_header.py` makes from the MSPM0 layer's current header (regenerate: `python3 gen_header.py ../stm32hal_on_mspm0/stm32_hal_mspm0.h > stm32_hal_tidrivers.h`). Run it before any commit in this folder.

## Build traps

- **CC2340R5 self-test: `use of undeclared identifier 'DWT'`** ([FAQ](../../../cc2340r5/FAQ.md#st-hal-layer-builds)). The DWT cycle counter is an Armv7-M and Armv8-M part; the CC2340R5 core is a Cortex-M0+ (Armv6-M) with none. `test/selftest.c` now guards it with `__ARM_ARCH_6M__` and reports T1 as SKIP there.
- **CC2340R5 link: `undefined symbol BatMonSupportLPF3_config`** ([FAQ](../../../cc2340r5/FAQ.md#st-hal-layer-builds)). The Temperature driver pulls in the battery monitor support, and this chip's SysConfig file must add the Temperature module. `boards/cc2340r5/st.syscfg` now does. `selftest_cc2340r5` builds (build only; no CC2340R5 was used).
- **`build.sh` stops with "the SDK makefile changed".** The build edits the SDK example's makefile in two places and now checks each matched once; a different SDK version needs the replacement looked at.
- **Paths with spaces** in the SDK, the sources or the output folder are quoted in the generated rules.

## Not built or not on this chip

DAC (none on the chip), I2C peripheral mode, timer input capture and output compare, RTC wake-up timer, LPTIM, Ethernet, USB, QSPI return `HAL_ERROR` or are absent. The CC2340R5 file has no TRNG instance (`HAL_RNG_Init` returns `HAL_ERROR`).

## Questions

Traps with logs (standby blocked, `SPI_open` NULL, silent `printf`, a hung timer callback, handler link errors): [cc2755p10/FAQ.md](../../../cc2755p10/FAQ.md).
