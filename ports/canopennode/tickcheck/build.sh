#!/bin/bash
# Clock-check image for the LP-MSPM0G3519 (TI Arm Clang, MSPM0 SDK DriverLib). BUILD ONLY. Output: out/tick.out
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
CLANG="$CC/bin/tiarmclang"
SYSCFG="${SYSCONFIG:-$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)}" || exit 2   # SysConfig 1.28.x; SYSCONFIG or FRL_SYSCONFIG overrides
B="$HERE/out"; G="$B/gen"; rm -rf "$B"; mkdir -p "$B/o" "$G"
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/tick.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -12 "$G/sysconfig.log"; exit 1; }
COMMON=(-mthumb -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft "@$G/device.opt" -I"$G" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -Wall)
cd "$B"; : > build.log
for f in "$G/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g351x_ticlang.c" "$HERE/main.c"; do
  "$CLANG" -Os "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o" >> build.log 2>&1 || { grep -E "error" build.log | head; echo BUILD FAILED; exit 1; }
done
"$CLANG" -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" \
  -Wl,-m,tick.map -Wl,--rom_model "-L$CC/lib" -llibc.a -o tick.out >> build.log 2>&1 || { grep -E "error|undefined" build.log | head; echo LINK FAILED; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' tick.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmsize" tick.out | tee size.txt; echo "built $B/tick.out"
