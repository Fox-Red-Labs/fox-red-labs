#!/bin/bash
# Build one step of the native path for the LP-MSPM0G3507. Steps: 0 all four drivers on the layer, 1 GPIO native, 2 GPIO and timer native,
# 3 GPIO, timer and SPI native, 4 all four native with the layer still linked (start-up and tick), 5 no layer linked at all.
#   build_step.sh <step 0-5>   (env OUT=<folder>, default out/); prints the size line; image: $OUT/np_step<n>/np_step<n>.out
# Extra compiler flags: NP_FLAGS="-DNP_..." (the mixing experiments).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; LAYER="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$LAYER/../../.." && pwd)"
S="${1:?step 0-5}"; N="np_step$S"; D="$HERE"; SYSCFG="$LAYER/test/selftest.syscfg"
pick() { if [ "$S" -ge "$2" ]; then echo "$D/dl/$1"; else echo "$D/st/$1"; fi; }   # driver $1 is native from step $2 on
SRC=("$D/main.c" "$(pick drv_gpio.c 1)" "$(pick drv_timer.c 2)" "$(pick drv_spi.c 3)" "$(pick drv_uart.c 4)")
FLAGS=(-DFR_SPI_INTERNAL_LOOPBACK ${NP_FLAGS:-})
if [ "$S" -lt 5 ]; then
  SRC+=("$D/plat/plat_hal.c")
  BOARD=mspm0g3507 exec "$LAYER/build.sh" "$N" "$SYSCFG" "${SRC[@]}" -DUSE_HAL_DRIVER "-I$D" "${FLAGS[@]}"
fi
# step 5: the same drivers, SysConfig's clock, DriverLib, TI's start-up file; no layer file is compiled or linked, and no layer header is included
SRC+=("$D/plat/plat_native.c")
. "$REPO/tools/frl/toolpaths.sh"
OUT="${OUT:-$LAYER/out}/$N"; GEN="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$GEN" "$OUT/obj"
SC=${FRL_SYSCONFIG_DIR:-$(ls -d /Applications/ti/sysconfig_1.2* | tail -1)}
"$SC/nodejs/node" "$SC/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --output "$GEN" "$SYSCFG" > "$OUT/sysconfig.log" 2>&1 || { tail -5 "$OUT/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
CF=(-O2 $ARCH "@$GEN/device.opt" "-I$GEN" "-I$D" "-I$SDK/source/third_party/CMSIS/Core/Include" "-I$SDK/source" -gdwarf-3 -Wall "${FLAGS[@]}")
cd "$OUT/obj"; i=0
for f in "${SRC[@]}" "$GEN/ti_msp_dl_config.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c"; do
  i=$((i+1)); "$CC/bin/tiarmclang" "${CF[@]}" -c "$f" -o "o$i.o" 2>> "$OUT/build.log" || { grep -m8 error "$OUT/build.log"; exit 1; }
done
"$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $(for k in $(seq 1 $i); do echo "o$k.o"; done) -l"$GEN/device.cmd.genlibs" "-L$SDK/source" "$GEN/device_linker.cmd" -Wl,-m,"$OUT/$N.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/$N.out" 2>> "$OUT/build.log" || { tail -8 "$OUT/build.log"; exit 1; }
[ -s "$OUT/$N.out" ] || { echo "link produced no image"; exit 1; }
python3 "$LAYER/image_proof.py" stamp "$OUT/$N.out"
"$CC/bin/tiarmsize" "$OUT/$N.out" | tail -2
echo "built $OUT/$N.out"
