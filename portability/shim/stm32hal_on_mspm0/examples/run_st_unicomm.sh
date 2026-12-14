#!/bin/bash
# Builds and runs, on the LP-MSPM0G5187, the layer's self-test with its I2C and SPI rows and two of ST's own example programs, unchanged; keeps logs/mspm0g5187/<name>-run<N>.log.
#   run_st_unicomm.sh <corpus folder> <run number>     (back the board up first; PROBE and CONSOLE come from the environment, as for run.sh)
# ST's SPI_FullDuplex_ComPolling_Master runs on the SPI block's internal loopback (-DFR_SPI_INTERNAL_LOOPBACK in the layer, not in the example), once more without it as a control.
# ST's I2C_TwoBoards_ComPolling master (-DMASTER_BOARD, a switch ST's main.c offers) talks to an address nobody answers: the log shows ST's retry loop and the bus's NACK.
# Both wait for a button, so the layer presses it for them (-DFR_PB_SCRIPT, see stm32_ll_mspm0.c).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; C="${1:?corpus folder}"; N="${2:?run number}"; OUTROOT="${OUT:-$HERE/out}"
: "${PROBE:?set PROBE to your probe serial}"
export BOARD=mspm0g5187
G0="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples"
build() {  # name, example folder, defines...
  local n="$1" d="$2"; shift 2
  OUT="$OUTROOT" build_or_die "$n" "$HERE/boards/mspm0g5187/selftest.syscfg" "$d/Src/main.c" "$d/Src/stm32g0xx_hal_msp.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" "$@" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_PB_SCRIPT
}
run() {  # name, seconds
  run_or_die "$PROBE" "$OUTROOT/$1/$1.out" "$HERE/logs/mspm0g5187/$1-run$N.log" "$2"
}
mkdir -p "$HERE/logs/mspm0g5187"
if [ "$N" = 1 ]; then
  OUT="$OUTROOT" build_or_die selftest_unicomm "$HERE/boards/mspm0g5187/selftest.syscfg" "$HERE/test/selftest.c" -DFR_BP_SENSORS
  build st_spi_polling_master "$G0/SPI/SPI_FullDuplex_ComPolling_Master" -DFR_SPI_INTERNAL_LOOPBACK
  build st_spi_noloop_control "$G0/SPI/SPI_FullDuplex_ComPolling_Master"
  build st_i2c_polling_master "$G0/I2C/I2C_TwoBoards_ComPolling" -DMASTER_BOARD -DFR_TRACE_I2C
fi
run selftest_unicomm 30
run st_spi_polling_master 8
run st_i2c_polling_master 6
[ "$N" = 1 ] && run st_spi_noloop_control 8
exit 0
