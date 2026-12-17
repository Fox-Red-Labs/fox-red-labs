#!/bin/bash
# Builds the bootloader and the test applications for the LP-MSPM0G5187 with TI Arm Clang, SysConfig and the MSPM0 SDK DriverLib. BUILD ONLY: never touches a probe or a board.
#   bash build.sh        -> out/bl.out, out/bl.bin, out/app_v1_A.bin, app_v1_B.bin, app_v2_*.bin, app_v3_*.bin (v3 never confirms itself), big/app_v1_*.bin and big/app_v2_*.bin (the same programs plus 48 kB of padding, for the long update tests), logs/size.txt
# Env: OUTDIR (default out), BL_WINDOW_MS (default 50), SYSCFG_TOOL, and MSPM0_SDK_INSTALL_DIR (the MSPM0 SDK 2.11.00.07 folder) and TICLANG_ARMCOMPILER (the TI Arm Clang 5.1.1.LTS folder).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SDK="${MSPM0_SDK_INSTALL_DIR:-/Applications/ti/mspm0_sdk_2_11_00_07}"; CC="${TICLANG_ARMCOMPILER:-/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS}"
[ -d "$SDK" ] && [ -d "$CC" ] || { echo "set MSPM0_SDK_INSTALL_DIR and TICLANG_ARMCOMPILER" >&2; exit 2; }
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL="${SYSCFG_TOOL:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
[ -x "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG_TOOL" >&2; exit 2; }
B="${OUTDIR:-$HERE/out}"; mkdir -p "$B" "$HERE/logs"
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
ok=1
# one program: name, syscfg, flash origin, flash length, extra compile flags, source
build_one() {
  local name="$1" syscfg="$2" org="$3" len="$4" extra="$5" src="$6"
  local D="$B/$name"; rm -rf "$D"; mkdir -p "$D/gen" "$D/o"
  cp "$syscfg" "$D/gen/$name.syscfg"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$D/gen" "$D/gen/$name.syscfg" > "$D/sysconfig.log" 2>&1 \
    || { echo "SysConfig failed: $D/sysconfig.log"; tail -5 "$D/sysconfig.log"; ok=0; return; }
  # linker file: the generated one with flash cut to this program's range, the vector table at its start, RAM 64 bytes short (the hand-over words), a 1 kB stack
  sed -E "s/^--stack_size=[0-9]+/--stack_size=1024/; s/(FLASH +\(RX\) +: origin = )0x00000000, length = 0x00020000/\1$org, length = $len/; s/(SRAM +\(RWX\) +: origin = 0x20200000, length = )0x00008000/\10x00007FC0/; s/^( *\.intvecs: +> )0x00000000/\1$org/" "$D/gen/device_linker.cmd" > "$D/linker.cmd"
  local COMMON=($ARCH -march=thumbv6m "@$D/gen/device.opt" $extra -I"$D/gen" -I"$HERE/common" "-I$SDK/source" "-I$SDK/source/ti/devices/msp" "-I$SDK/source/third_party/CMSIS/Core/Include" \
    -gdwarf-3 -Wall -Wextra -ffunction-sections -fdata-sections -fno-strict-aliasing)
  : > "$D/build.log"
  "$CLANG" -O2 "${COMMON[@]}" -c "$D/gen/ti_msp_dl_config.c" -o "$D/o/cfg.o" >> "$D/build.log" 2>&1 || ok=0
  "$CLANG" -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c" -o "$D/o/startup.o" >> "$D/build.log" 2>&1 || ok=0
  "$CLANG" -Os "${COMMON[@]}" -c "$src" -o "$D/o/main.o" >> "$D/build.log" 2>&1 || ok=0
  [ $ok = 1 ] || { echo "compile failed: $D/build.log"; grep -E "error" "$D/build.log" | head; return; }
  "$CLANG" $ARCH -Wl,-u,_c_int00 "$D"/o/*.o -Wl,--unused_section_elimination=on -l"$D/gen/device.cmd.genlibs" "-L$SDK/source" "$D/linker.cmd" \
    -Wl,-m,"$D/$name.map" -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o "$D/$name.out" >> "$D/build.log" 2>&1 || { ok=0; echo "link failed: $D/build.log"; grep -iE "error|undefined|overflow|does not fit" "$D/build.log" | head -20; return; }
  # no section may land in NONMAIN
  if grep -E '^ +(BCR|BSL)_CONFIG ' "$D/$name.map" | awk '$4!="00000000"{bad=1} END{exit bad}'; then :; else echo "NONMAIN USED in $name"; ok=0; return; fi
  "$CC/bin/tiarmobjcopy" -O binary "$D/$name.out" "$D/$name.bin"
}
BLW="${BL_WINDOW_MS:-50}"
build_one bl "$HERE/bootloader/bl.syscfg" 0x00000000 0x00002000 "-DBL_WINDOW_MS=${BLW}U" "$HERE/bootloader/bl_main.c"
[ $ok = 1 ] || exit 1
cp "$B/bl/bl.out" "$B/bl.out"; cp "$B/bl/bl.bin" "$B/bl.bin"
for slot in A B; do
  org=$([ $slot = A ] && echo 0x00002800 || echo 0x00011400)
  for v in 1 2 3 big1 big2; do
    case $v in big*) ver=${v#big};; *) ver=$v;; esac
    extra="-DAPP_VERSION=$ver"
    [ $v = 3 ] && extra="$extra -DNO_CONFIRM"; case $v in big*) extra="$extra -DAPP_PAD_KB=48";; esac
    build_one "app_${v}_$slot" "$HERE/app/app.syscfg" $org 0x0000E800 "$extra" "$HERE/app/app_main.c"
    [ $ok = 1 ] || exit 1
    case $v in big*) mkdir -p "$B/big"; dst="$B/big/app_v${ver}_$slot";; *) dst="$B/app_v${v}_$slot";; esac
    cp "$B/app_${v}_$slot/app_${v}_$slot.bin" "$dst.bin"; cp "$B/app_${v}_$slot/app_${v}_$slot.out" "$dst.out"
  done
done
{
  echo "bootloader (limit 8192 bytes of flash), BL_WINDOW_MS=$BLW"
  "$CC/bin/tiarmsize" "$B/bl.out"
  echo "bl.bin bytes: $(wc -c < "$B/bl.bin" | tr -d ' ')"
  echo "application images (binary, bytes):"
  for f in "$B"/app_v*_*.bin "$B"/big/app_v*_*.bin; do echo "$(basename "$(dirname "$f")")/$(basename "$f") $(wc -c < "$f" | tr -d ' ')"; done
  "$CC/bin/tiarmsize" "$B/app_v2_A.out"
} | sed "s#$B/##g" | tee "$HERE/logs/size.txt"
echo "built in $B"
