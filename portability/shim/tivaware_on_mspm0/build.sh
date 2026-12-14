#!/bin/bash
# Build one TivaWare-style program for the LP-MSPM0G3507 against the shim, from the terminal.
#   build.sh <example> [-DFLAGS]      example = the file name (without .c) of examples/<name>.c, TI's own source, unchanged;
#                                     the build first checks the file against the git blob hash in upstream.json
# Output: out/<example>/<example>.out. Needs the MSPM0 SDK, SysConfig and TI Arm Clang (found like frl finds them).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; CORE="$HERE/../mspm0_core"
. "$REPO/tools/frl/toolpaths.sh"
NAME="$1"; shift
SRC="$HERE/examples/$NAME.c"
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN"
SC=$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)
python3 -I - "$HERE" "$NAME" <<'PY' || exit 1
import json, subprocess, sys
h, n = sys.argv[1:3]
u = json.load(open(h + "/upstream.json"))["files"]["examples/%s.c" % n]
g = subprocess.check_output(["git", "hash-object", h + "/examples/%s.c" % n], text=True).strip()
if g != u["blob"]:
    sys.exit("example %s differs from upstream (%s vs %s)" % (n, g, u["blob"]))
print("unchanged from upstream:", n, g[:10])
PY
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$CORE/base.syscfg" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
# the SysConfig linker file reserves a 512-byte stack; vsnprintf behind UARTprintf needs more
sed -i.bak "s/--stack_size=512/--stack_size=${FR_STACK:-2048}/" "$GEN/device_linker.cmd"
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
CF="-O2 $ARCH @$GEN/device.opt -I$GEN -I$HERE/include -I$HERE -I$CORE -include $HERE/fr_tiva_mspm0.h -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -Wno-unused-function -Wno-unused-variable $*"
mkdir -p "$OUT/obj"; cd "$OUT/obj"
i=0; for f in "$SRC" "$HERE/fr_tiva_mspm0.c" "$CORE/fr_core.c" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c"; do
  i=$((i+1)); "$CC/bin/tiarmclang" $CF -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 "error" "$OUT/build.log"; exit 1; }
done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -2
echo "built $OUT/$NAME.out"
