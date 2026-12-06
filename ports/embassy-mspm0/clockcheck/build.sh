#!/bin/bash
# Build the oscillator check (clockcheck/main.c) for the LP-MSPM0C1104 with TI Arm Clang. Output: $OUT/clockcheck.out
# Needs the MSPM0 SDK, TI Arm Clang and SysConfig; tools/frl/toolpaths.sh finds the SDK and compiler (FRL_MSPM0_SDK, FRL_TICLANG override).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../../.." && pwd)"
[ -n "${SDK:-}" ] && [ -n "${CC:-}" ] && TOOLPATHS_KEEP=1
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
SYSCFG=${SYSCFG:-$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)} || exit 2
OUT=${OUT:?set OUT to a scratch folder}
mkdir -p "$OUT/gen"; cd "$OUT"
cp "$SDK/examples/nortos/LP_MSPM0C1104/driverlib/sysctl_frequency_clock_counter/sysctl_frequency_clock_counter.syscfg" fcc.syscfg
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output gen fcc.syscfg > syscfg.log 2>&1
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
CFLAGS="-O2 $ARCH @gen/device.opt -Igen -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall"
"$CC/bin/tiarmclang" $CFLAGS -c "$HERE/main.c" -o main.o
"$CC/bin/tiarmclang" $CFLAGS -c gen/ti_msp_dl_config.c -o ti_msp_dl_config.o
"$CC/bin/tiarmclang" $CFLAGS -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0c110x_ticlang.c" -o startup.o
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 main.o ti_msp_dl_config.o startup.o -lgen/device.cmd.genlibs "-L$SDK/source" gen/device_linker.cmd \
  -Wl,-m,clockcheck.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o clockcheck.out
"$CC/bin/tiarmsize" clockcheck.out
