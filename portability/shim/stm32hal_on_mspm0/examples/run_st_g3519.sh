#!/bin/bash
# Builds (build) or runs (run) ST's own STM32CubeG0 examples, unchanged, on the LP-MSPM0G3519; logs go to logs/mspm0g3519/<name>-run<N>.log.
#   run_st_g3519.sh build <corpus folder>              builds every example in the table below into $OUT (default: out/ in the layer folder)
#   run_st_g3519.sh run <corpus folder> <name> <N> [seconds]     flashes one and captures its console (PROBE and CONSOLE come from the environment)
# Examples that wait for the user button run with -DFR_PB_SCRIPT (the layer presses it); SPI runs on the block's internal loopback.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; MODE="${1:?build|run}"; C="${2:?corpus folder}"; OUTROOT="${OUT:-$HERE/out}"
export BOARD=mspm0g3519
G0="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples"
# name|folder under Examples|extra flags
TABLE="st_gpio_iotoggle|GPIO/GPIO_IOToggle|-DLED4_GPIO_CLK_ENABLE()=(void)0 -DLED4_PIN=GPIO_PIN_0 -DLED4_GPIO_PORT=GPIOA
st_gpio_exti|GPIO/GPIO_EXTI|-DFR_TRACE_BSP -DFR_PB_SCRIPT
st_spi_polling_master|SPI/SPI_FullDuplex_ComPolling_Master|-DFR_SPI_INTERNAL_LOOPBACK -DFR_TRACE_BSP -DFR_PB_SCRIPT
st_spi_noloop_control|SPI/SPI_FullDuplex_ComPolling_Master|-DFR_TRACE_BSP -DFR_PB_SCRIPT
st_tim_timebase|TIM/TIM_TimeBase|-DFR_TRACE_BSP
st_tim_pwmoutput|TIM/TIM_PWMOutput|-DFR_TRACE_BSP
st_adc_multichannel|ADC/ADC_MultiChannelSingleConversion|-DFR_TRACE_BSP -DFR_PB_SCRIPT
st_adc_singleconv_it|ADC/ADC_SingleConversion_TriggerSW_IT|-DFR_TRACE_BSP -DFR_TRACE_ADC -DFR_PB_SCRIPT
st_dac_simple|DAC/DAC_SimpleConversion|-DFR_TRACE_BSP -DFR_PB_SCRIPT
st_crc_example|CRC/CRC_Example|-DFR_TRACE_BSP
st_iwdg_reset|IWDG/IWDG_Reset|-DFR_TRACE_BSP -DFR_PB_SCRIPT
st_rtc_calendar|RTC/RTC_Calendar|-DFR_TRACE_BSP
st_flash_eraseprogram|FLASH/FLASH_EraseProgram|-DFR_TRACE_BSP -DFLASH_BASE=0x60000u -DFLASH_SIZE=0x10000u"
if [ "$MODE" = build ]; then
  while IFS='|' read -r n d fl; do
    D="$G0/$d"; srcs=("$D/Src/main.c" "$D/Src/stm32g0xx_hal_msp.c" "$D/Src/stm32g0xx_it.c"); [ -f "$D/Src/stm32g0xx_hal_msp.c" ] || srcs=("$D/Src/main.c" "$D/Src/stm32g0xx_it.c")
    printf '%s: ' "$n"; OUT="$OUTROOT" build_or_die "$n" "$HERE/boards/mspm0g3519/selftest.syscfg" "${srcs[@]}" "-I$D/Inc" $fl -DSTM32G071xx -DUSE_HAL_DRIVER
  done <<< "$(grep -E "^${ONLY:-}" <<< "$TABLE")"
elif [ "$MODE" = run ]; then
  n="${3:?name}"; N="${4:?run number}"; mkdir -p "$HERE/logs/mspm0g3519"
  : "${PROBE:?}" "${CONSOLE:?}"
  OUT="$OUTROOT" run_or_die "$PROBE" "$OUTROOT/$n/$n.out" "$HERE/logs/mspm0g3519/$n-run$N.log" "${5:-12}"
else echo "run_st_g3519.sh: unknown mode '$MODE' (build or run)" >&2; exit 2
fi
