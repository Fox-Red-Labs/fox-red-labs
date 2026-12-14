#!/bin/bash
# ST's unchanged examples on the LP-EM-CC2755P10, one log each:  run_st_examples.sh <corpus folder> <run number> <name...>   (names: gpio_iotoggle tim_timebase crc_example uart_printf)
# Back the board up first (frl backup). PROBE and CONSOLE come from the environment. Logs: logs/cc2755p10/st_<name>${TAG}-run<N>.log (TAG, for example -postfix, is in the name when set). BUILD_ONLY=1 builds and stops.
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"; C="${1:?corpus folder}"; N="${2:?run number}"; shift 2
: "${PROBE:?set PROBE}"; : "${CONSOLE:?set CONSOLE}"
OUT="${OUT:-$HERE/out}"; export OUT; L="$HERE/logs/cc2755p10"; mkdir -p "$L"
G0="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples"; F4="$C/STM32CubeF4/Projects/STM32F411RE-Nucleo/Examples"
for n in "$@"; do
  case "$n" in
    gpio_iotoggle) { [ "$N" != 1 ] || "$HERE/examples/build_st.sh" st_$n "$G0/GPIO/GPIO_IOToggle" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_GPIO; } || exit 1; S=16;;
    tim_timebase)  { [ "$N" != 1 ] || "$HERE/examples/build_st.sh" st_$n "$G0/TIM/TIM_TimeBase" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP; } || exit 1; S=16;;
    crc_example)   { [ "$N" != 1 ] || EXCLUDE="stm32g0xx_hal_msp.c" "$HERE/examples/build_st.sh" st_$n "$G0/CRC/CRC_Example" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP; } || exit 1; S=14;;
    uart_printf)   { [ "$N" != 1 ] || "$HERE/examples/build_st.sh" st_$n "$F4/UART/UART_Printf" -DSTM32F411xE -DUSE_HAL_DRIVER; } || exit 1; S=14;;
    *) echo "unknown $n"; continue;;
  esac
  [ -n "${BUILD_ONLY:-}" ] && continue
  PARITY=$([ "$n" = uart_printf ] && echo O || echo N) BAUD=$([ "$n" = uart_printf ] && echo 9600 || echo 115200) "$HERE/run_retry.sh" "$OUT/st_$n/st_$n.out" "$L/st_$n${TAG:-}-run$N.log" "$S" > /dev/null 2>&1 || echo "st_$n run $N: flash exit nonzero"
  echo "st_$n run $N: $(tail -1 "$L/st_$n${TAG:-}-run$N.log.flash")"
done
