#!/bin/bash
# Build one TI DriverLib-only program (no STM32 layer) for the small boards, for the size comparison in SIZES.md.
#   BOARD=mspm0l1306|mspm0c1104 [FR_OPT=-Oz] build_dl.sh <out-name> <main.c> [-DFLAGS]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
case "${BOARD:?set BOARD}" in mspm0l1306) STARTUP=startup_mspm0l130x_ticlang.c; SYSCFG="$HERE/boards/mspm0l1306/selftest.syscfg"; D="-DFR_BOARD_L1306=1";; mspm0c1104) STARTUP=startup_mspm0c110x_ticlang.c; SYSCFG="$HERE/boards/mspm0c1104/selftest.syscfg"; D="-DFR_BOARD_C1104=1";; *) echo "unknown BOARD"; exit 1;; esac
NAME="$1"; SRC="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2
OUT="${OUT:-$HERE/out}/$NAME"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN/../obj"
SC=${FRL_SYSCONFIG_DIR:-$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)}
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$SYSCFG" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
CF=("${FR_OPT:--O2}" $ARCH "@$GEN/device.opt" "-I$GEN" "-I$SDK/source/third_party/CMSIS/Core/Include" "-I$SDK/source" -ffunction-sections -fdata-sections $D "$@")   # an array: a path with a space stays one argument
cd "$OUT/obj"; i=0
for f in "$SRC" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$STARTUP"; do i=$((i+1)); "$CC/bin/tiarmclang" "${CF[@]}" -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 error "$OUT/build.log"; exit 1; }; done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$NAME.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$NAME.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
[ -s "$OUT/$NAME.out" ] || { echo "link produced no image"; exit 1; }
python3 "$HERE/image_proof.py" stamp "$OUT/$NAME.out"
"$CC/bin/tiarmsize" "$OUT/$NAME.out" | tail -1
