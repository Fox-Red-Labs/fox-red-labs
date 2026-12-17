#!/bin/bash
# Builds the OpenBLT bootloader and the demo applications for the LP-MSPM0G5187 with TI Arm Clang, SysConfig and the MSPM0 SDK DriverLib. BUILD ONLY: never touches a probe or a board.
#   bash build.sh   -> out/bl.out, out/bl.bin, out/app_v1.srec, out/app_v2.srec, out/app_v3big.srec (v3 carries 48 kB of padding for the download-time test), logs/size.txt
# Env: OUTDIR (default out), BL_SIZE (bootloader flash reserved, default 0x2000), BACKDOOR_MS (default 1000), SYSCFG_TOOL, MSPM0_SDK_INSTALL_DIR, TICLANG_ARMCOMPILER.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; OB="$ROOT/third-party/openblt/Target/Source"; TGT="$HERE/Target/Source/ARMCM0_MSPM0"
SDK="${MSPM0_SDK_INSTALL_DIR:-}"; CC="${TICLANG_ARMCOMPILER:-}"
[ -d "$SDK" ] && [ -d "$CC" ] || { echo "set MSPM0_SDK_INSTALL_DIR and TICLANG_ARMCOMPILER" >&2; exit 2; }
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL="${SYSCFG_TOOL:-}"
[ -x "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG_TOOL" >&2; exit 2; }
B="${OUTDIR:-$HERE/out}"; mkdir -p "$B" "$HERE/logs"
BL_SIZE="${BL_SIZE:-0x2000}"; BDMS="${BACKDOOR_MS:-1000}"
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
ok=1
# flash_layout.c: one entry per 1 kB sector from the end of the bootloader to the end of the 128 kB flash
mkdir -p "$B/layout"
{ echo "/* written by build.sh: 1 kB erase sectors of the MSPM0G5187 main flash above the bootloader (BL_SIZE=$BL_SIZE) */"; echo "#define BOOT_FLASH_APP_BASE ($BL_SIZE)"
  echo "static const tFlashSector flashLayout[] ="; echo "{"
  for ((a=BL_SIZE; a<0x20000; a+=0x400)); do printf "  { 0x%08X, 0x400, %d },\n" $a $(( (a - BL_SIZE) / 0x400 )); done; echo "};"; } > "$B/layout/flash_layout.c"
# one program: name, syscfg, flash origin, flash length, extra flags, sources...
build_one() {
  local name="$1" syscfg="$2" org="$3" len="$4" extra="$5"; shift 5
  local D="$B/$name"; rm -rf "$D"; mkdir -p "$D/gen" "$D/o"
  cp "$syscfg" "$D/gen/$name.syscfg"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$D/gen" "$D/gen/$name.syscfg" > "$D/sysconfig.log" 2>&1 \
    || { echo "SysConfig failed: $D/sysconfig.log"; tail -5 "$D/sysconfig.log"; ok=0; return; }
  # linker file: the generated one with flash cut to this program's range, vector table at its start, RAM 64 bytes short (the statistics block), a 1 kB stack;
  # the application also gets the checksum word at vector table + 0xC0
  local cs=""; [ "$org" != "0x00000000" ] && cs="\n    .blt_cs: > $(printf '0x%08X' $((org + 0xC0)))"
  sed -E "s/^--stack_size=[0-9]+/--stack_size=1024/; s/(FLASH +\(RX\) +: origin = )0x00000000, length = 0x00020000/\1$org, length = $len/; s/(SRAM +\(RWX\) +: origin = 0x20200000, length = )0x00008000/\10x00007FC0/; s/^( *\.intvecs: +> )0x00000000/\1$org$cs/" "$D/gen/device_linker.cmd" > "$D/linker.cmd"
  local COMMON=($ARCH -march=thumbv6m "@$D/gen/device.opt" $extra -I"$D/gen" -I"$HERE/bootloader" -I"$TGT" -I"$B/layout" -I"$OB" "-I$SDK/source" "-I$SDK/source/ti/devices/msp" "-I$SDK/source/third_party/CMSIS/Core/Include" \
    -gdwarf-3 -Wall -Wno-unused-parameter -ffunction-sections -fdata-sections -fno-strict-aliasing)
  : > "$D/build.log"
  "$CLANG" -O2 "${COMMON[@]}" -c "$D/gen/ti_msp_dl_config.c" -o "$D/o/cfg.o" >> "$D/build.log" 2>&1 || ok=0
  "$CLANG" -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c" -o "$D/o/startup.o" >> "$D/build.log" 2>&1 || ok=0
  local i=0; for src in "$@"; do i=$((i+1)); "$CLANG" -Os "${COMMON[@]}" -c "$src" -o "$D/o/s$i.o" >> "$D/build.log" 2>&1 || ok=0; done
  [ $ok = 1 ] || { echo "compile failed: $D/build.log"; grep -E "error" "$D/build.log" | head; return; }
  "$CLANG" $ARCH -Wl,-u,_c_int00 "$D"/o/*.o -Wl,--unused_section_elimination=on -l"$D/gen/device.cmd.genlibs" "-L$SDK/source" "$D/linker.cmd" \
    -Wl,-m,"$D/$name.map" -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o "$D/$name.out" >> "$D/build.log" 2>&1 || { ok=0; echo "link failed: $D/build.log"; grep -iE "error|undefined|overflow|does not fit" "$D/build.log" | head -20; return; }
  if grep -E '^ +(BCR|BSL)_CONFIG ' "$D/$name.map" | awk '$4!="00000000"{bad=1} END{exit bad}'; then :; else echo "NONMAIN USED in $name"; ok=0; return; fi
  "$CC/bin/tiarmobjcopy" -O binary "$D/$name.out" "$D/$name.bin"
}
CORE=("$OB/asserts.c" "$OB/backdoor.c" "$OB/boot.c" "$OB/com.c" "$OB/cop.c" "$OB/events.c" "$OB/file.c" "$OB/infotable.c" "$OB/mb.c" "$OB/net.c" "$OB/xcp.c")
PORT=("$TGT/cpu.c" "$TGT/flash.c" "$TGT/flash_hw.c" "$TGT/nvm.c" "$TGT/rs232.c" "$TGT/timer.c")
build_one bl "$HERE/bootloader/bl.syscfg" 0x00000000 "$BL_SIZE" "-DBOOT_BACKDOOR_ENTRY_TIMEOUT_MS=${BDMS}" "$HERE/bootloader/main.c" "${CORE[@]}" "${PORT[@]}"
[ $ok = 1 ] || exit 1
cp "$B/bl/bl.out" "$B/bl.out"; cp "$B/bl/bl.bin" "$B/bl.bin"
for v in 1 2 3; do
  extra="-DAPP_VERSION=$v"; [ $v = 3 ] && extra="$extra -DAPP_PAD_KB=48"
  build_one "app_v$v" "$HERE/app/app.syscfg" "$(printf '0x%08X' $((BL_SIZE)))" "$(printf '0x%08X' $((0x20000 - BL_SIZE)))" "$extra" "$HERE/app/app_main.c"
  [ $ok = 1 ] || exit 1
  # S-record for the host tool: binary-to-srec via objcopy
  "$CC/bin/tiarmobjcopy" -O srec "$B/app_v$v/app_v$v.out" "$B/app_v$v.srec"
  cp "$B/app_v$v/app_v$v.out" "$B/app_v$v.out"
done
{
  echo "bootloader (flash reserved: $((BL_SIZE)) bytes), BACKDOOR_MS=$BDMS"
  "$CC/bin/tiarmsize" "$B/bl.out"
  echo "bl.bin bytes: $(wc -c < "$B/bl.bin" | tr -d ' ')"
  for v in 1 2 3; do echo "app_v$v.srec bytes: $(wc -c < "$B/app_v$v.srec" | tr -d ' ')"; "$CC/bin/tiarmsize" "$B/app_v$v.out"; done
} | sed "s#$B/##g" | tee "$HERE/logs/size.txt"
echo "built in $B"
