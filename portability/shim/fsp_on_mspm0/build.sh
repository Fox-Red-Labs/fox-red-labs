#!/bin/bash
# Build one FSP-style example for the LP-MSPM0G3507 against the shim, from the terminal.
#   build.sh <example> [-DFLAGS]      example = a folder under examples/ (the example's own .c and .h files, unchanged);
#                                     its hal_data.c and hal_data.h come from board/examples/<example>/
# Output: out/<example>/<example>.out. Needs the MSPM0 SDK, SysConfig and TI Arm Clang (found like frl finds them).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; CORE="$HERE/../mspm0_core"
. "$REPO/tools/frl/toolpaths.sh"
NAME="$1"; shift
SRCDIR="$HERE/examples/$NAME"; BRD="$HERE/board/examples/$NAME"
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
SCLI="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2   # FRL_SYSCONFIG overrides
SC="$(dirname "$SCLI")"
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$CORE/base.syscfg" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
# the SysConfig linker file reserves a 512-byte stack; vsnprintf behind PRINTF and the RTT text needs more
sed -i.bak "s/--stack_size=512/--stack_size=${FR_STACK:-2048}/" "$GEN/device_linker.cmd"
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
CF="-O2 $ARCH @$GEN/device.opt -I$GEN -I$SRCDIR -I$BRD -I$HERE/board -I$HERE -I$CORE -include $HERE/fr_fsp_mspm0.h -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -Wno-unused-function -Wno-unused-variable $*"
mkdir -p "$OUT/obj"; cd "$OUT/obj"
i=0; for f in "$SRCDIR"/*.c "$BRD/hal_data.c" "$HERE/board/fsp_support.c" "$HERE/fr_fsp_mspm0.c" "$CORE/fr_core.c" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c"; do
  i=$((i+1)); "$CC/bin/tiarmclang" $CF -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }
done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
echo "built $OUT/$NAME.out"
