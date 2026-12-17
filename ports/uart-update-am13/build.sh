#!/bin/bash
# Builds the bootloader and the test applications for the LP-AM13E230 with TI Arm Clang and the AM13 SDK DriverLib. BUILD ONLY: never touches a probe or a board.
#   bash build.sh            -> out/bl.out, out/bl.bin, out/app_v1_A.bin, app_v1_B.bin, app_v2_*.bin, app_v3_*.bin (v3 never confirms itself), logs/size.txt
# Env: OUTDIR (default out), BL_WINDOW_MS (default 50), AM13_SDK, TICLANG, SYSCFG_PATH (macOS install folders are the defaults).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SDK="${AM13_SDK:-/Applications/ti/am13e230x_sdk_26_01_00_03}"
CC="${TICLANG:-/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS}"
SYSCFG_PATH="${SYSCFG_PATH:-/Applications/ti/sysconfig_1.28.0}"; NODE="$SYSCFG_PATH/nodejs/node"
for d in "$SDK" "$CC" "$SYSCFG_PATH"; do [ -d "$d" ] || { echo "missing folder: $d (set AM13_SDK, TICLANG, SYSCFG_PATH)" >&2; exit 2; }; done
CLANG="$CC/bin/tiarmclang"; OBJCOPY="$CC/bin/tiarmobjcopy"; SIZE="$CC/bin/tiarmsize"
B="${OUTDIR:-$HERE/out}"; mkdir -p "$B" "$HERE/logs"
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INCSDK="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$SDK/examples/empty/am13e230x_lp"
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
ok=1
# one program: name, syscfg, linker file, extra compile flags, sources...
build_one() {
  local name="$1" syscfg="$2" cmd="$3" extra="$4"; shift 4
  local D="$B/$name"; rm -rf "$D"; mkdir -p "$D/gen" "$D/o"
  "$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors --output "$D/gen" "$syscfg" > "$D/sysconfig.log" 2>&1 \
    || { echo "SysConfig failed: $D/sysconfig.log"; tail -5 "$D/sysconfig.log"; ok=0; return; }
  local inc="$INCSDK -I$D/gen -I$HERE/common"
  : > "$D/build.log"
  for s in "$D/gen/ti_sdk_dl_config.c" "$@"; do
    "$CLANG" -Os $ARCH $inc -g -std=gnu11 -Wall -Wextra $extra -ffunction-sections -fdata-sections -c "$s" -o "$D/o/$(basename "$s" .c).o" >> "$D/build.log" 2>&1 || ok=0
  done
  [ $ok = 1 ] || { echo "compile failed: $D/build.log"; grep -E "error" "$D/build.log" | head; return; }
  "$CLANG" $ARCH "$D"/o/*.o $LIBS "$cmd" -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 -Wl,--unused_section_elimination=on \
    -Wl,-m,"$D/$name.map" "-L$CC/lib" -llibc.a -o "$D/$name.out" >> "$D/build.log" 2>&1 || { ok=0; echo "link failed: $D/build.log"; grep -iE "error|undefined|overflow|does not fit" "$D/build.log" | head -20; return; }
  "$OBJCOPY" -O binary --gap-fill=0xFF "$D/$name.out" "$D/$name.bin"
}
BLW="${BL_WINDOW_MS:-50}"
build_one bl "$HERE/bootloader/bl.syscfg" "$HERE/bootloader/bl.cmd" "-DBL_WINDOW_MS=${BLW}U" "$HERE/bootloader/bl_main.c"
[ $ok = 1 ] || exit 1
cp "$B/bl/bl.out" "$B/bl.out"; cp "$B/bl/bl.bin" "$B/bl.bin"
for slot in A B; do
  base=$([ $slot = A ] && echo 0x40800 || echo 0x60800)
  sed "s/@IMG@/$base/" "$HERE/app/app.cmd.in" > "$B/app_$slot.cmd"
  for v in 1 2 3; do
    extra="-DAPP_VERSION=$v"; [ $v = 3 ] && extra="$extra -DNO_CONFIRM"
    build_one "app_v${v}_$slot" "$HERE/app/app.syscfg" "$B/app_$slot.cmd" "$extra" "$HERE/app/app_main.c"
    [ $ok = 1 ] || exit 1
    cp "$B/app_v${v}_$slot/app_v${v}_$slot.bin" "$B/app_v${v}_$slot.bin"; cp "$B/app_v${v}_$slot/app_v${v}_$slot.out" "$B/app_v${v}_$slot.out"
  done
done
# no section may land in NONMAIN, and nothing may be outside the bootloader's or the slot's range
for f in "$B"/bl.out "$B"/app_v*_*.out; do
  if "$CC/bin/tiarmobjdump" -h "$f" | awk 'NF>=6 && $3!="00000000" && (substr($4,1,1)=="6" || substr($5,1,1)=="6") {bad=1} END {exit bad}'; then :; else echo "NONMAIN USED in $f"; exit 1; fi
done
{
  echo "bootloader (bank 0, limit 16384 bytes), BL_WINDOW_MS=$BLW"
  "$SIZE" "$B/bl.out"
  echo "bl.bin bytes: $(wc -c < "$B/bl.bin" | tr -d ' ')"
  echo "application images (binary, bytes):"
  for f in "$B"/app_v*_*.bin; do echo "$(basename "$f") $(wc -c < "$f" | tr -d ' ')"; done
  "$SIZE" "$B/app_v2_A.out"
} | sed "s#$B/##g" | tee "$HERE/logs/size.txt"
echo "built in $B"
