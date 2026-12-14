#!/bin/bash
# Build the EDUMKII analog-accelerometer capture firmware for the LP-MSPM0G5187. Usage: build_analog.sh   (same tools as launchpad/build.sh; prints the .out folder)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; BASE="$HERE/../core"; LP="$HERE/../launchpad"
: "${FRL_REPO:?set FRL_REPO (read only; only toolenv.py is used)}"
SDK="${MSPM0_SDK:-/Applications/ti/mspm0_sdk_2_11_00_07}"; export FRL_MSPM0_SDK="$SDK"
export FRL_SYSCONFIG="${FRL_SYSCONFIG:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
EX="$SDK/examples/nortos/LP_MSPM0G5187/driverlib/uart_rw_multibyte_fifo_poll"
W="${DD_WORK:-${TMPDIR:-/tmp}/dd-analog}"; rm -rf "$W"; mkdir -p "$W"; cp -R "$EX" "$W/ex"; cd "$W/ex"
rm -f ti_msp_dl_config.c ti_msp_dl_config.h; rm -rf ticlang/*.out ticlang/*.o* ticlang/*.d
python3 - <<'PY'
p = "uart_rw_multibyte_fifo_poll.syscfg"; s = open(p).read()
old = "targetBaudRate           = 9600"; assert old in s; s = s.replace(old, "targetBaudRate           = 921600")
s += '''
/* ADC: KXTC9 X, Y, Z on PB14 = A0_21, PB15 = A0_20, PB16 = A0_19; reference VDDA (default), sequence of three, polled */
const ADC12  = scripting.addModule("/ti/driverlib/ADC12", {}, false);
const ADC121 = ADC12.addInstance();
ADC121.$name                 = "ADC12_0";
ADC121.sampClkSrc            = "DL_ADC12_CLOCK_ULPCLK";
ADC121.sampClkDiv            = "DL_ADC12_CLOCK_DIVIDE_8";
ADC121.powerDownMode         = "DL_ADC12_POWER_DOWN_MODE_MANUAL";
ADC121.samplingOperationMode = "sequence";
ADC121.endAdd                = 2;
ADC121.sampleTime0           = "40 us";
ADC121.enabledInterrupts     = ["DL_ADC12_INTERRUPT_MEM2_RESULT_LOADED"];
ADC121.adcMem0chansel        = "DL_ADC12_INPUT_CHAN_21";
ADC121.adcMem1chansel        = "DL_ADC12_INPUT_CHAN_20";
ADC121.adcMem2chansel        = "DL_ADC12_INPUT_CHAN_19";
ADC121.peripheral.$assign    = "ADC0";
'''
open(p, "w").write(s)
PY
grep -q 921600 uart_rw_multibyte_fifo_poll.syscfg
cp "$HERE"/main_analog.c "$HERE"/dd_gate_samples.c "$HERE"/dd_gate_samples.h "$HERE"/dd_capture.c "$HERE"/dd_capture.h "$BASE"/dd_core.c "$BASE"/dd_hal.h "$LP"/dd_hal_lp5187.c "$BASE"/dd_store.h "$BASE"/dd_core.h "$BASE"/dd_config.h .
printf '#include "dd_core.c"\n#include "dd_capture.c"\n#include "dd_gate_samples.c"\n#include "dd_hal_lp5187.c"\n#include "main_analog.c"\n' > uart_rw_multibyte_fifo_poll.c
tools=(); while IFS= read -r -d '' a; do tools+=("$a"); done < <(python3 "$FRL_REPO/tools/frl/toolenv.py" mspm0)
(cd ticlang && make "${tools[@]}" 2>&1 | tail -20)
ls -l ticlang/*.out && /Applications/ti/ti-cgt-armllvm_release/bin/tiarmsize ticlang/*.out
echo "$W/ex/ticlang"
