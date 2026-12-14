#!/bin/bash
# Build one unchanged Mbed program for the LP-MSPM0G3507 against mbed.h, from the terminal.
#   OUT=$PWD/out ./build.sh <name>|all      name = a file under examples/ without .cpp
# The build stops when a copied main.cpp no longer matches the git blob hash in upstream.json ("0 lines changed" is checked every time).
# Output: out/<name>/<name>.out. Needs the MSPM0 SDK, SysConfig and TI Arm Clang (found like frl finds them).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; CORE="$HERE/../mspm0_core"
ARD="$REPO/ports/arduino-core-ti/mspm0/variants/lp_mspm0g3507"
. "$REPO/tools/frl/toolpaths.sh"
NAMES="$1"; shift || true
[ "$NAMES" = all ] && NAMES=$(cd "$HERE/examples" && ls *.cpp | sed 's/\.cpp$//')
for NAME in $NAMES; do
  SRC="$HERE/examples/$NAME.cpp"
  WANT=$(python3 -c "import json,sys; print(json.load(open('$HERE/upstream.json'))['files']['examples/$NAME.cpp']['blob'])")
  HAVE=$(git hash-object "$SRC")
  [ "$WANT" = "$HAVE" ] || { echo "FAIL: examples/$NAME.cpp is not the upstream file (blob $HAVE, expected $WANT)"; exit 1; }
  OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
  SC=$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)
  "$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$CORE/base.syscfg" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
  sed -i.bak "s/--stack_size=512/--stack_size=${FR_STACK:-2048}/" "$GEN/device_linker.cmd"
  ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
  CF="-O2 $ARCH @$GEN/device.opt -I$GEN -I$HERE -I$CORE -I$ARD -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -ffunction-sections -fdata-sections -Wno-macro-redefined -Wall -Wno-unused-function -Wno-unused-variable"
  mkdir -p "$OUT/obj"; ( cd "$OUT/obj"
  "$CC/bin/tiarmclang" $CF -x c++ -std=gnu++17 -fno-exceptions -fno-rtti -include "$HERE/mbed.h" -c "$SRC" -o o1.o 2> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }
  "$CC/bin/tiarmclang" $CF -x c++ -std=gnu++17 -fno-exceptions -fno-rtti -c "$HERE/mbed_on_mspm0.cpp" -o o2.o 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }
  i=2; for f in "$CORE/fr_core.c" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c"; do
    i=$((i+1)); "$CC/bin/tiarmclang" $CF -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }
  done
  "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc++.a -llibc++abi.a -llibc.a -llibclang_rt.builtins.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
  echo "$NAME: $("$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -1)" )
  OUT="$(dirname "$OUT")"
done
