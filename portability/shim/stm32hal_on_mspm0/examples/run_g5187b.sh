#!/bin/bash
# Second pass on the LP-MSPM0G5187: the clock layer's self-test, ST's clock set-up examples, the two examples whose numbers change with the clock layer, and the CubeMX pin hook.
#   run_g5187b.sh <corpus folder> <run number> <stage>     stages: clock | rcc | changed | cmx | cmx2     (back the board up first; PROBE, CONSOLE and OPENOCD come from the environment)
# Logs: logs/mspm0g5187/<name>-run<N>.log; the programs with no console text also get <name>-run<N>.state, the layer's clock state (fr_clk) read through the debugger.
# Nothing is wired. Set CMX_DIR to the folder ioc2ti.py wrote its files to (stage cmx), BUILD_ONLY=1 to build and stop.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; C="${1:?corpus folder}"; N="${2:?run number}"; STAGE="${3:?stage}"; OUTROOT="${OUT:-$HERE/out}"
: "${PROBE:?set PROBE}"; : "${OPENOCD:?set OPENOCD}"
export BOARD=mspm0g5187
G0="$C/STM32CubeG0/Projects/NUCLEO-G071RB"; F4="$C/STM32CubeF4/Projects/STM32F411RE-Nucleo/Examples"
SYS="$HERE/boards/mspm0g5187/selftest.syscfg"; L="$HERE/logs/mspm0g5187"; mkdir -p "$L"
NM="${TIARMNM:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-armllvm* | tail -1)/bin/tiarmnm}"      # TIARMNM names another tiarmnm
LOCK=(python3 "$HERE/../../../tools/frl/lock.py" exec --serial "$PROBE" --)
b() { OUT="$OUTROOT" build_or_die "$@"; }
run() { BAUD="${BAUD:-115200}" run_or_die "$PROBE" "$OUTROOT/$1/$1.out" "$L/$1-run$N.log" "$2"; }
state() {  # name: after run(), read fr_clk (12 words) and the GPIOA/GPIOB output registers three times, 300 ms apart, with the CPU running in between
  local a; a=$("$NM" "$OUTROOT/$1/$1.out" | awk '$3=="fr_clk"{print "0x"$1}'); [ -n "$a" ] || { echo "no fr_clk in $1" >&2; exit 1; }
  "${LOCK[@]}" "$OPENOCD/bin/openocd" -s "$OPENOCD/openocd/scripts" -c "adapter serial $PROBE" -f interface/xds110.cfg -c "adapter speed 1000" -c "set DAP_SWD_ID 0x6ba02477" -f target/ti_mspm0.cfg \
    -c "mspm0x.cpu configure -event examine-start {}" -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled" -c init \
    -c "halt" -c "echo fr_clk"  -c "mdw $a 12" -c "mdw 0x400A1280 1" -c "mdw 0x400A3280 1" -c "resume" -c "sleep 300" \
    -c "halt" -c "mdw 0x400A1280 1" -c "mdw 0x400A3280 1" -c "resume" -c "sleep 300" -c "halt" -c "mdw 0x400A1280 1" -c "mdw 0x400A3280 1" -c "resume" -c shutdown > "$L/$1-run$N.ocd" 2>&1
  grep -E "^(fr_clk|0x)" "$L/$1-run$N.ocd" > "$L/$1-run$N.state" || { echo "no clock state read for $1 (see $L/$1-run$N.ocd)" >&2; exit 1; }
  # the label and the debugger's id echo also match the pattern: the read counts only when all eight "0x<address>: <words>" lines came back (the 12 clock words and six register reads)
  [ "$(grep -cE '^0x[0-9a-f]+:' "$L/$1-run$N.state")" -ge 8 ] || { echo "clock state of $1 is incomplete: fewer than 8 register lines (see $L/$1-run$N.ocd)" >&2; exit 1; }
  rm -f "$L/$1-run$N.ocd"
}
case "$STAGE" in
clock)
  [ "$N" = 1 ] && b selftest_clock "$SYS" "$HERE/test/selftest_clock.c" -DFR_SPI_INTERNAL_LOOPBACK
  [ -n "${BUILD_ONLY:-}" ] && exit 0
  run selftest_clock 40 ;;
rcc)   # ST's LL example (G0) and HAL example (F4), unchanged. Both only blink an LED: the clock state is read through the debugger.
  if [ "$N" = 1 ]; then
    d="$G0/Examples_LL/RCC/RCC_UseHSI_PLLasSystemClock"
    b st_rcc_ll_pll "$SYS" "$d/Src/main.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" -DSTM32G071xx -DUSE_FULL_LL_DRIVER -DFR_PB_SCRIPT -DFR_PB_SCRIPT_LL
    d="$F4/RCC/RCC_ClockConfig"
    b st_rcc_clockconfig_f4 "$SYS" "$d/Src/main.c" "$d/Src/stm32f4xx_it.c" "-I$d/Inc" -DSTM32F411xE -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_PB_SCRIPT
  fi
  [ -n "${BUILD_ONLY:-}" ] && exit 0
  run st_rcc_ll_pll 14; state st_rcc_ll_pll
  run st_rcc_clockconfig_f4 14; state st_rcc_clockconfig_f4 ;;
changed)
  if [ "$N" = 1 ]; then
    d="$G0/Examples/I2C/I2C_TwoBoards_ComPolling"
    b st_i2c_polling_master2 "$SYS" "$d/Src/main.c" "$d/Src/stm32g0xx_hal_msp.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" -DMASTER_BOARD -DFR_TRACE_I2C -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_PB_SCRIPT
    d="$G0/Examples/ADC/ADC_SingleConversion_TriggerTimer_DMA"
    b st_adc_timer_dma2 "$SYS" "$d/Src/main.c" "$d/Src/stm32g0xx_hal_msp.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_PB_SCRIPT
  fi
  [ -n "${BUILD_ONLY:-}" ] && exit 0
  run st_i2c_polling_master2 6; run st_adc_timer_dma2 14 ;;
cmx)   # ST's LL GPIO_InfiniteLedToggling_Init with the pin ioc2ti.py chose (CMX_DIR holds st_pinmap.h and the .syscfg)
  d="$G0/Examples_LL/GPIO/GPIO_InfiniteLedToggling_Init"
  [ "$N" = 1 ] && b st_cmx_led "$CMX_DIR/GPIO_InfiniteLedToggling_Init.syscfg" "$d/Src/main.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" "-I$CMX_DIR" -DSTM32G071xx -DUSE_FULL_LL_DRIVER -DFR_ST_PINMAP
  [ -n "${BUILD_ONLY:-}" ] && exit 0
  run st_cmx_led 4; state st_cmx_led ;;
cmx2)  # ST's HAL TIM_OCInactive: four GPIO outputs on PC0 to PC3, which the hook moves to TI pins (CMX_DIR from ioc2ti.py)
  d="$G0/Examples/TIM/TIM_OCInactive"
  [ "$N" = 1 ] && b st_cmx_oc "$CMX_DIR/TIM_OCInactive.syscfg" "$d/Src/main.c" "$d/Src/stm32g0xx_hal_msp.c" "$d/Src/stm32g0xx_it.c" "-I$d/Inc" "-I$CMX_DIR" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_ST_PINMAP
  [ -n "${BUILD_ONLY:-}" ] && exit 0
  run st_cmx_oc 6; state st_cmx_oc ;;
*) echo "run_g5187b.sh: unknown stage '$STAGE' (clock, rcc, changed, cmx or cmx2)" >&2; exit 2;;
esac
exit 0
