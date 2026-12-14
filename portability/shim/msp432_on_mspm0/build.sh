#!/bin/bash
# Build one MSP432 DriverLib example for the LP-MSPM0G3507 against the shim, from the terminal.
#   build.sh <example>      examples/<example>.c is TI's MSP432P401R example, unchanged
# Output: out/<example>/<example>.out. Needs the MSPM0 SDK, SysConfig and TI Arm Clang (found like frl finds them).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; CORE="$HERE/../mspm0_core"
. "$REPO/tools/frl/toolpaths.sh"
NAME="$1"; shift
SRC="$HERE/examples/$NAME.c"
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
python3 "$HERE/check_upstream.py" || exit 1
SC=$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$CORE/base.syscfg" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
CF="-O2 $ARCH @$GEN/device.opt -I$GEN -I$HERE/include -I$HERE -I$CORE -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -Wno-unused-function -Wno-unused-variable $*"
mkdir -p "$OUT/obj"; cd "$OUT/obj"
i=0; for f in "$SRC" "$HERE/fr_msp432_mspm0.c" "$CORE/fr_core.c" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c"; do
  i=$((i+1)); "$CC/bin/tiarmclang" $CF -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }
done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
echo "built $OUT/$NAME.out"
