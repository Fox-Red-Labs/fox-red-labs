#!/bin/bash
# Builds and runs three of ST's own example programs, unchanged, on the LP-MSPM0G5187 and keeps one log each.
#   run_st_examples.sh <corpus folder> <run number>     (back the board up first; the board's probe lock is the caller's)
# Each example is compiled from its own Src and Inc folders with the layer force-included; nothing in the example is edited.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; C="${1:?corpus folder}"; N="${2:?run number}"; OUTROOT="${OUT:-$HERE/out}"
export BOARD=mspm0g5187
G0="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples"; F4="$C/STM32CubeF4/Projects/STM32F411RE-Nucleo/Examples"
build() {  # name, example folder, defines, files...
  local n="$1" d="$2" defs="$3"; shift 3; local src=(); for f in "$@"; do src+=("$d/Src/$f"); done
  OUT="$OUTROOT" build_or_die "$n" "$HERE/boards/mspm0g5187/selftest.syscfg" "${src[@]}" "-I$d/Inc" $defs -DUSE_HAL_DRIVER -DFR_TRACE_BSP
}
run() {  # name, seconds, baud, parity, log suffix; PROBE and CONSOLE come from the environment (run.sh requires them)
  : "${PROBE:?set PROBE to your probe serial}"
  BAUD="$3" PARITY="$4" run_or_die "$PROBE" "$OUTROOT/$1/$1.out" "$HERE/logs/mspm0g5187/$1-run$N${5:-}.log" "$2"
}
mkdir -p "$HERE/logs/mspm0g5187"
build st_uart_printf "$F4/UART/UART_Printf" "-DSTM32F411xE" main.c stm32f4xx_hal_msp.c stm32f4xx_it.c
build st_tim_timebase "$G0/TIM/TIM_TimeBase" "-DSTM32G071xx" main.c stm32g0xx_hal_msp.c stm32g0xx_it.c
build st_hal_timebase_tim "$F4/HAL/HAL_TimeBase_TIM" "-DSTM32F411xE" main.c stm32f4xx_hal_timebase_tim.c stm32f4xx_it.c
# a program that prints once at boot is garbled while the debugger verifies the flash, so this one is flashed without the read-back
NOVERIFY=1 run st_uart_printf 8 9600 O
run st_tim_timebase 14 115200 N
run st_hal_timebase_tim 14 115200 N
