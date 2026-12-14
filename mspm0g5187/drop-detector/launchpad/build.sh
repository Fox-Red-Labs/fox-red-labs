#!/bin/bash
# Build the LaunchPad firmware (simulated sensor, serial console) from the SDK example uart_rw_multibyte_fifo_poll. Usage: build.sh
# Needs: MSPM0 SDK 2.11.00.07, SysConfig 1.28, TI Arm Clang. FRL_REPO is this repository's checkout (only tools/frl/toolenv.py is used, read only).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; CORE="$HERE/../core"
: "${FRL_REPO:?set FRL_REPO to this repository checkout}"
SDK="${MSPM0_SDK:-/Applications/ti/mspm0_sdk_2_11_00_07}"; export FRL_MSPM0_SDK="$SDK"
export FRL_SYSCONFIG="${FRL_SYSCONFIG:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
EX="$SDK/examples/nortos/LP_MSPM0G5187/driverlib/uart_rw_multibyte_fifo_poll"
W="${DD_WORK:-${TMPDIR:-/tmp}/dd-launchpad}"; rm -rf "$W"; mkdir -p "$W"; cp -R "$EX" "$W/ex"; cd "$W/ex"
rm -f ti_msp_dl_config.c ti_msp_dl_config.h; rm -rf ticlang/*.out ticlang/*.o* ticlang/*.d
# console at 115200 instead of the example's 9600
sed -i '' 's/targetBaudRate           = 9600/targetBaudRate           = 115200/' uart_rw_multibyte_fifo_poll.syscfg
grep -q 115200 uart_rw_multibyte_fifo_poll.syscfg
# unity build under the example's own file name, so its makefile compiles it unchanged
cp "$HERE"/main.c "$HERE"/dd_pins.h "$HERE"/dd_hal_lp5187.c "$CORE"/dd_*.c "$CORE"/dd_*.h .
printf '#include "dd_core.c"\n#include "dd_store.c"\n#include "dd_hal_lp5187.c"\n#include "main.c"\n' > uart_rw_multibyte_fifo_poll.c
tools=(); while IFS= read -r -d '' a; do tools+=("$a"); done < <(python3 "$FRL_REPO/tools/frl/toolenv.py" mspm0)
(cd ticlang && make "${tools[@]}" 2>&1 | tail -20)
ls -l ticlang/*.out && /Applications/ti/ti-cgt-armllvm_release/bin/tiarmsize ticlang/*.out
echo "$W/ex/ticlang"
