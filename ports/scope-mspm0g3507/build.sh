#!/bin/bash
# Scope example for the LP-MSPM0G3507: TI Arm Clang, MSPM0 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
#   bash build.sh   -> out/scope.out, out/scope.map, out/build.log, out/size.txt
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG="${SYSCONFIG:-$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)}" || exit 2
B="${OUTDIR:-$HERE/out}"; G="$B/gen"; rm -rf "$B/o"; mkdir -p "$B/o" "$G"
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/scope.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
COMMON=(-mthumb -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft "@$G/device.opt" -I"$G" -I"$HERE/scope" -I"$HERE/board" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -Wall -Werror=implicit-function-declaration -ffunction-sections -fdata-sections)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c" -o o/startup.o
cc1 -Os "${COMMON[@]}" -c "$HERE/board/main.c" -o o/main.o
cc1 -O2 "${COMMON[@]}" -c "$HERE/board/lockin.c" -o o/lockin.o
cc1 -Os "${COMMON[@]}" -c "$HERE/scope/scope.c" -o o/scope.o
sed -E "s/^--stack_size=[0-9]+/--stack_size=1024/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,scope.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o scope.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' scope.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmsize" scope.out | tee size.txt
echo "built $B/scope.out"
