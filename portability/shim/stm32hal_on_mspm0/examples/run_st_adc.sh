#!/bin/bash
# Builds and runs, on the LP-MSPM0G5187: the self-test with the ADC channel rows, ST's ADC_SingleConversion_TriggerSW_IT (STM32CubeG0) unchanged, and a pull-up and
# pull-down sweep of every header ADC pin read through the debugger. One run per call; keeps logs/mspm0g5187/<name>-run<N>.log.
#   run_st_adc.sh <corpus folder> <run number>     (back the board up first; PROBE and CONSOLE come from the environment; the sweep needs OPENOCD pointing at xPack OpenOCD)
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; . "$HERE/runlib.sh"; C="${1:?corpus folder}"; N="${2:?run number}"; OUTROOT="${OUT:-$HERE/out}"
: "${PROBE:?set PROBE to your probe serial}"; : "${OPENOCD:?set OPENOCD to the xPack OpenOCD folder}"
export BOARD=mspm0g5187
D="$C/STM32CubeG0/Projects/NUCLEO-G071RB/Examples/ADC/ADC_SingleConversion_TriggerSW_IT"; L="$HERE/logs/mspm0g5187"; mkdir -p "$L"
LOCK=(python3 "$HERE/../../../tools/frl/lock.py" exec --serial "$PROBE" --)
if [ "$N" = 1 ]; then
  OUT="$OUTROOT" build_or_die selftest_adc "$HERE/boards/mspm0g5187/selftest.syscfg" "$HERE/test/selftest.c"
  OUT="$OUTROOT" build_or_die st_adc_singleconv_it "$HERE/boards/mspm0g5187/selftest.syscfg" "$D/Src/main.c" "$D/Src/stm32g0xx_hal_msp.c" "$D/Src/stm32g0xx_it.c" "-I$D/Inc" -DSTM32G071xx -DUSE_HAL_DRIVER -DFR_TRACE_BSP -DFR_TRACE_ADC -DFR_PB_SCRIPT
  OUT="$OUTROOT" build_or_die adc_pull_probe "$HERE/boards/mspm0g5187/selftest.syscfg" "$HERE/test/adc_g5187_probe.c"
fi
run_or_die "$PROBE" "$OUTROOT/selftest_adc/selftest_adc.out" "$L/selftest_adc-run$N.log" 30
run_or_die "$PROBE" "$OUTROOT/st_adc_singleconv_it/st_adc_singleconv_it.out" "$L/st_adc_singleconv_it-run$N.log" 26
# the sweep keeps its results in RAM (gAdcMap): flash it, let it finish, read the structure back and decode it
run_or_die "$PROBE" "$OUTROOT/adc_pull_probe/adc_pull_probe.out" "$L/adc_pull_probe-run$N.console" 6
ADDR=$("${TIARMNM:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-armllvm* | tail -1)/bin/tiarmnm}" "$OUTROOT/adc_pull_probe/adc_pull_probe.out" | awk '$3=="gAdcMap"{print "0x"$1}')
"${LOCK[@]}" "$OPENOCD/bin/openocd" -s "$OPENOCD/openocd/scripts" -c "adapter serial $PROBE" -f interface/xds110.cfg -c "adapter speed 1000" -c "set DAP_SWD_ID 0x6ba02477" -f target/ti_mspm0.cfg \
  -c "mspm0x.cpu configure -event examine-start {}" -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled" -c init -c halt -c "mdw $ADDR 162" -c resume -c shutdown > "$L/adc_pull_probe-run$N.ocd" 2>&1
grep "^0x2" "$L/adc_pull_probe-run$N.ocd" > "$L/adc_pull_probe-run$N.dump" || { echo "no gAdcMap words read back (see $L/adc_pull_probe-run$N.ocd)" >&2; exit 1; }
rm -f "$L/adc_pull_probe-run$N.ocd"
rm -f "$L/adc_pull_probe-run$N.console" "$L/adc_pull_probe-run$N.console.flash"
RC=0; python3 "$HERE/examples/check_logs_unicomm.py" "$L/adc_pull_probe-run$N.dump" > "$L/adc_pull_probe-run$N.log" || RC=1
cat "$L/adc_pull_probe-run$N.log"
exit $RC
