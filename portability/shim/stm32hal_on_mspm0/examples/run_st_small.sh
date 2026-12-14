#!/bin/bash
# Builds ST's own example programs, unchanged, for the LP-MSPM0L1306 and LP-MSPM0C1104 (and runs them with run_st_small.sh run ...).
#   run_st_small.sh build <board> <corpus folder>          builds every example in the list; prints one line each (size or the first error)
#   run_st_small.sh run <board> <name> <seconds> <run no>   flashes out/<name>/<name>.out and captures the console to logs/<board>/<name>-run<N>.log (PROBE, CONSOLE set)
# <corpus folder> holds STM32CubeG0 and STM32CubeF4 (the layer's coverage corpus, coverage/fetch.sh). Nothing in the examples is edited.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; MODE="$1"; BOARD="$2"; export BOARD
if [ "$MODE" = build ]; then
  C="$3"; G0="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples"; F4="$C/STM32CubeF4/Projects/STM32F411RE-Nucleo/Examples"
  OUTROOT="${OUT:-$HERE/out}"
  b() {  # name, example folder, defines, files...
    local n="$1-${BOARD#mspm0}" d="$2" defs="$3"; shift 3; local src=(); for f in "$@"; do src+=("$d/Src/$f"); done
    printf '%-34s ' "$n"   # a failed build is listed and the rest still build, but the script exits non-zero at the end
    if ( OUT="$OUTROOT" FR_STACK=${FR_STACK:-256} build_or_die "$n" "$HERE/boards/$BOARD/selftest.syscfg" "${src[@]}" "-I$d/Inc" $defs -DUSE_HAL_DRIVER ${TRACE:-} ) > "$OUTROOT/.b.$$" 2>&1; then cut -c1-150 "$OUTROOT/.b.$$"; else FAILS=$((FAILS+1)); grep -m1 -E "error" "$OUTROOT/.b.$$" | cut -c1-150 || true; fi
    rm -f "$OUTROOT/.b.$$"
  }
  mkdir -p "$OUTROOT"; FAILS=0
  b st_gpio_iotoggle "$G0/GPIO/GPIO_IOToggle" "-DSTM32G071xx" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  b st_uart_printf "$F4/UART/UART_Printf" "-DSTM32F411xE" main.c stm32f4xx_hal_msp.c stm32f4xx_it.c
  # these two hold the trace UART's handle (140 bytes) and print from inside ST's code: 256 bytes of stack ran into .bss on the LP-MSPM0C1104 (logs/mspm0c1104/silent-cause-2026-12-12/)
  FR_STACK=416 TRACE=-DFR_TRACE_BSP b st_tim_timebase "$G0/TIM/TIM_TimeBase" "-DSTM32G071xx" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  b st_iwdg_reset "$G0/IWDG/IWDG_Reset" "-DSTM32G071xx" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  b st_pwr_sleep "$G0/PWR/PWR_SLEEP" "-DSTM32G071xx -DFR_STARTUP_DELAY_MS=3000" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  b st_pwr_standby "$G0/PWR/PWR_STANDBY" "-DSTM32G071xx -DFR_STARTUP_DELAY_MS=3000" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  FR_STACK=520 TRACE=-DFR_TRACE_BSP b st_lptim_pulsecounter "$G0/LPTIM/LPTIM_PulseCounter" "-DSTM32G071xx -DFR_LPTIM_FABRIC -DFR_LPTIM_GEN_HZ=1000u -DFR_STARTUP_DELAY_MS=3000" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  b st_iwdg_pb "$G0/IWDG/IWDG_Reset" "-DSTM32G071xx -DFR_TRACE_BSP -DFR_PB_SCRIPT" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  b st_adc_multichannel "$G0/ADC/ADC_MultiChannelSingleConversion" "-DSTM32G071xx" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
  [ "$FAILS" -eq 0 ] || { echo "$FAILS build(s) FAILED" >&2; exit 1; }
else
  : "${PROBE:?}" "${CONSOLE:?}"; N="$3"; SEC="$4"; RUN="$5"; mkdir -p "$HERE/logs/$BOARD"
  python3 "$HERE/../../../tools/frl/lock.py" exec --serial "$PROBE" -- "$HERE/run.sh" "${OUT:-$HERE/out}/$N/$N.out" "$HERE/logs/$BOARD/$N-run$RUN.log" "$SEC" > /dev/null || { echo "RUN FAILED: $N (see $N-run$RUN.log.flash)" >&2; exit 1; }
fi
