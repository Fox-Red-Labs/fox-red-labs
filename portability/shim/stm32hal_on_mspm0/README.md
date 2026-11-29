# STM32 HAL on the LP-MSPM0G3507

Short answer: a header and one C file answer ST's HAL calls with MSPM0 DriverLib, so code written for the HAL builds for the LP-MSPM0G3507 with no change to the calls. 15 of 16 self-test checks pass on the board and 1 is skipped, the PWM pin level, which needs a wire from PA26 to an input (the run after the UART DMA fix, 2026-11-13). The table of calls, what differs and the runs is [docs/porting/stm32-hal.md](../../../docs/porting/stm32-hal.md).

Terms: [vocab](../../../docs/vocab.md). Checked 2026-11-12: MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, one LP-MSPM0G3507.

| File | What it is |
|---|---|
| `stm32_hal_mspm0.h` | ST's types, enums and call names for GPIO, EXTI, UART, I2C, SPI, ADC, TIM, flash and IWDG; force-included by `build.sh` |
| `stm32_hal_mspm0.c` | the implementation on DriverLib; every pin the shim routes is one line there |
| `fr_pincm_g3507.h` | PINCM number for each GPIOA and GPIOB pin, written by `gen_pincm.py` from TI's `mspm0g350x.h` |
| `include/` | header-name forwarders (`stm32g0xx_hal.h`, `stm32f4xx_hal.h` and the other families) and a stub for newlib's `_ansi.h` |
| `test/selftest.c`, `test/selftest.syscfg` | the self-test: one PASS, FAIL or SKIP line per table row, no wires needed |
| `build.sh`, `run.sh` | build from the terminal; flash and capture the console (back the board up first) |
| `logs/` | every self-test run; `selftest-final.log` is the one the table cites |

Build and run:

```bash
OUT=$PWD/out ./build.sh selftest test/selftest.syscfg test/selftest.c
python3 ../../../tools/frl/lock.py exec --serial <probe> -- ./run.sh out/selftest/selftest.out logs/run.log 22
```

If a line reads FAIL or SKIP, the table row says why. Known: UART receive by DMA returns one stale byte first; the PWM pin and the ADC need wires to be checked against a known input.
