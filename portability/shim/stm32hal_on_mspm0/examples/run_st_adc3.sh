#!/bin/bash
# Builds and runs, on the LP-MSPM0G5187: the self-test with the analog watchdog and timer-trigger DMA rows, and ST's ADC examples (STM32CubeG0) unchanged:
# ADC_AnalogWatchdog (the pin floating, held by its pull-up, held by its pull-down), ADC_SingleConversion_TriggerTimer_DMA, ADC_MultiChannelSingleConversion,
# ADC_SingleConversion_TriggerSW_IT again as the regression, and ST's LL example Examples_LL/ADC/ADC_SingleConversion_TriggerSW_Init. One run per call; keeps logs/mspm0g5187/<name>-run<N>.log.
#   run_st_adc3.sh <corpus folder> <run number>     (back the board up first; PROBE and CONSOLE come from the environment, as for run.sh)
# Nothing is wired: ST's DAC calls drive PA11 (the 8-bit DAC inside COMP0) into the air, -DFR_PB_SCRIPT presses the button, and
# -DFR_ADC_BENCH_PULL_UP / -DFR_ADC_BENCH_PULL_DOWN hold the converted pin at a rail with its internal pull (the layer's bench options, not in the examples).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; C="${1:?corpus folder}"; N="${2:?run number}"; OUTROOT="${OUT:-$HERE/out}"
: "${PROBE:?set PROBE to your probe serial}"
export BOARD=mspm0g5187
A="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples/ADC"
build() {  # name, example folder, defines...
  local n="$1" d="$A/$2"; shift 2
  OUT="$OUTROOT" build_or_die "$n" "$HERE/boards/mspm0g5187/selftest.syscfg" "$d/Src/main.c" "$d/Src/stm32g0xx_hal_msp.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" "$@" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_PB_SCRIPT
}
buildll() {  # name, LL example folder, defines...
  local n="$1" d="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples_LL/ADC/$2"; shift 2
  OUT="$OUTROOT" build_or_die "$n" "$HERE/boards/mspm0g5187/selftest.syscfg" "$d/Src/main.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" "$@" -DSTM32G071xx -DUSE_FULL_LL_DRIVER -DFR_PB_SCRIPT -DFR_PB_SCRIPT_LL -DFR_TRACE_ADC
}
run() {  # name, seconds
  run_or_die "$PROBE" "$OUTROOT/$1/$1.out" "$HERE/logs/mspm0g5187/$1-run$N.log" "$2"
}
mkdir -p "$HERE/logs/mspm0g5187"
if [ "$N" = 1 ]; then
  OUT="$OUTROOT" build_or_die selftest_adc3 "$HERE/boards/mspm0g5187/selftest.syscfg" "$HERE/test/selftest.c"
  build st_adc_awd_float ADC_AnalogWatchdog
  build st_adc_awd_up ADC_AnalogWatchdog -DFR_ADC_BENCH_PULL_UP
  build st_adc_awd_down ADC_AnalogWatchdog -DFR_ADC_BENCH_PULL_DOWN
  build st_adc_timer_dma ADC_SingleConversion_TriggerTimer_DMA
  build st_adc_multichannel ADC_MultiChannelSingleConversion
  build st_adc_singleconv_it ADC_SingleConversion_TriggerSW_IT -DFR_TRACE_ADC
  buildll ll_adc_sw ADC_SingleConversion_TriggerSW_Init
fi
[ -n "${BUILD_ONLY:-}" ] && exit 0      # BUILD_ONLY=1: build the images and stop (no board needed)
run selftest_adc3 40
run st_adc_awd_float 14
run st_adc_awd_up 14
run st_adc_awd_down 14
run st_adc_timer_dma 14
run st_adc_multichannel 12
run st_adc_singleconv_it 26
run ll_adc_sw 16
exit 0
