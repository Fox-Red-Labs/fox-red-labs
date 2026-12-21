#!/bin/bash
# Build the hardware-AES against tiny-AES-c timing image for one board. BUILD ONLY: never touches a probe or a board.
#   ./build_aes.sh <board> [-O2]    board: cc2340r5 | cc2755p10 | mspm0g3519 | mspm0g5187 | mspm33c321a   (default -O2, the rows' level)
# Output: $AES_OUT/aes-<board>/ (image.out, image.map, build-id.txt, and for the CC boards image.hex and ccfg.txt); default ./out.
# The hardware path is TI's AESECB driver (CC boards), DriverLib AESADV (MSPM0G3519, MSPM0G5187, MSPM33C321A). The software path is
# tiny-AES-c, fetched at a pinned commit by fetch_tiny_aes.sh. The CC and MSPM0 images time AES-128 ECB; the MSPM33 image times AES-256 ECB.
# Tools are found the way frl finds them; FRL_F3_SDK, FRL_MSPM0_SDK, FRL_MSPM33_SDK, FRL_SYSCONFIG, FRL_TICLANG choose.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; TP="$REPO/tools/frl/toolpath.py"
BOARD="${1:?board}"; OPT="${2:--O2}";
# LP-AM13E230 (BUILDS, NOT RUN: written 2026-12-20): ./build_aes.sh am13e230 [O2] -> $AM13_OUT/aes-<opt>/crypto.out (default ./out/am13e230). Note the option has no dash.
# Hardware AES-256 ECB through DriverLib against tiny-AES-c, 200 MHz, source am13e230/bench/crypto/main.c; AM13E2x SDK 26.01.00.03, TI Arm Clang 5.1.1.LTS.
if [ "$BOARD" = am13e230 ]; then shift; exec "$HERE/../am13-run/build_am13.sh" aes "${@#-}"; fi
 OUT="${AES_OUT:-$PWD/out}"; B="$OUT/aes-$BOARD"
V="$("$HERE/fetch_tiny_aes.sh")" || { echo "could not fetch tiny-AES-c"; exit 2; }
rm -rf "$B"; mkdir -p "$B/gen"; G="$B/gen"; : > "$B/build.log"
SYSCFG_TOOL="$(python3 "$TP" sysconfig)" || exit 2
CGT="$(python3 "$TP" ticlang --path)" || exit 2; CLANG="$CGT/bin/tiarmclang"
BID="$BOARD-aes-${OPT#-}-$(date +%Y%m%d%H%M%S)"; ok=1
LABEL="$OPT"; [ "$OPT" = -O2 ] && LABEL="-O2 (as the MSPM0G3507 run)"   # the label the stored CC images carry, so their sizes reproduce
cc1() { echo "$CLANG $*" >> "$B/build.log"; "$CLANG" "$@" >> "$B/build.log" 2>&1 || ok=0; }
finish() {
  [ $ok = 1 ] || { echo "BUILD FAILED (see $B/build.log)"; grep -iE "error|undefined" "$B/build.log" | head -10; exit 1; }
  echo "$BID" > "$B/build-id.txt"
  grep -E '^ +(FLASH|SRAM) ' "$B/image.map"; echo "built $B/image.out ($BID)"
}
case "$BOARD" in
cc2340r5|cc2755p10)
  SDK="$(python3 "$TP" f3_sdk --path)" || exit 2
  if [ "$BOARD" = cc2340r5 ]; then ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft"
  else ARCH="-mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 -I$SDK/tfm_s/build/cc27xxx10/production_full/Release/export/tfm/inc -I$SDK/source/third_party/tfm/interface/include -Wl,--search_path=$SDK/tfm_s"; fi
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/$BOARD/aes.syscfg" > "$B/syscfg.log" 2>&1 || { echo "SysConfig failed: $B/syscfg.log"; exit 1; }
  COMMON=(-mthumb $ARCH "@$G/ti_utils_build_compiler.opt" -I"$G" -I"$HERE/common" -I"$HERE/cc" -I"$V" "-I$SDK/source" "-I$SDK/kernel/nortos" "-I$SDK/kernel/nortos/posix" -gdwarf-3 -Wall)
  for f in "$HERE/cc/tb.c" "$HERE/cc2340r5/main_nortos.c" "$G"/ti_*.c; do [ -f "$f" ] && cc1 -O2 "${COMMON[@]}" -DTB_LOG_BYTES=4096 -DTB_BUILD_ID="\"$BID\"" -DTB_OPT="\"$LABEL\"" -c "$f" -o "$B/$(basename "${f%.c}").o"; done
  cc1 "$OPT" "${COMMON[@]}" -w -c "$V/aes.c" -o "$B/tiny_aes.o"
  cc1 "$OPT" "${COMMON[@]}" -c "$HERE/cc/aes_main.c" -o "$B/aes_main.o"
  if [ $ok = 1 ]; then
    sed -E "s/^--stack_size=[0-9]+/--stack_size=4096/; s/^--heap_size=[0-9]+/--heap_size=0/" "$HERE/$BOARD/lpf3_nortos.cmd" > "$B/linker.cmd"
    ( cd "$B" && "$CLANG" $ARCH -Wl,-u,_c_int00 ./*.o "-L$SDK/source" "-L$SDK/kernel/nortos" "-Wl,--search_path=$G" "$G/ti_utils_build_linker.cmd.genlibs" ./linker.cmd \
        "-Wl,-m,image.map" -Wl,--rom_model -Wl,--warn_sections "-L$CGT/lib" -llibc.a -o image.out ) >> "$B/build.log" 2>&1 || ok=0
  fi
  [ $ok = 1 ] && { "$SDK/tools/common/crc_tool/crc_tool" patch-image --elf "$B/image.out" --symbol-prefix ti_utils_build_GenMap_sym_CRC --output "$B/image.out" >> "$B/build.log" 2>&1 || ok=0; }
  [ $ok = 1 ] && { "$CGT/bin/tiarmobjcopy" -O ihex "$B/image.out" "$B/image.hex" >> "$B/build.log" 2>&1 || ok=0; }
  if [ $ok = 1 ]; then
    for p in allowDebugPort allowEnergyTrace allowFlashVerify allowFlashProgram allowChipErase allowToolsClientMode allowReturnToFactory; do
      grep -qE "\.$p[[:space:]]*=[[:space:]]*CCFG_PERMISSION_ALLOW" "$G/ti_devices_config.c" || { echo "CCFG CHECK FAILED: $p is not CCFG_PERMISSION_ALLOW"; exit 1; }
    done
    echo "cc23 CCFG: the debug, erase and program permissions are CCFG_PERMISSION_ALLOW" > "$B/ccfg.txt"
  fi
  rm -f "$B"/*.o; finish;;
mspm0g3519|mspm0g5187)
  TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"     # SDK and CC
  ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/mspm0/${BOARD#mspm0}.syscfg" > "$B/syscfg.log" 2>&1 || { echo "SysConfig failed: $B/syscfg.log"; exit 1; }
  case "$BOARD" in mspm0g3519) SU=startup_mspm0g351x_ticlang.c;; *) SU=startup_mspm0g518x_ticlang.c;; esac
  [ -f "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$SU" ] || SU="$(ls "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/" | grep -i "${BOARD#mspm0g}" | head -1)"
  CF="$OPT $ARCH @$G/device.opt -I$G -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -I$HERE/mspm0 -gdwarf-3 -Wall -Wno-unused-function"
  cc1 $CF -c "$HERE/mspm0/tb.c" -o "$B/tb.o"
  cc1 $CF -c "$G/ti_msp_dl_config.c" -o "$B/ti_msp_dl_config.o"
  cc1 $CF -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$SU" -o "$B/startup.o"
  cc1 $CF -w -I"$V" -c "$V/aes.c" -o "$B/tiny_aes.o"
  cc1 $CF -I"$V" -c "$HERE/mspm0/aes_main.c" -o "$B/aes_main.o"
  sed "s/--stack_size=[0-9]*/--stack_size=2048/" "$G/device_linker.cmd" > "$B/device_linker.cmd"
  ( cd "$B" && "$CLANG" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" ./device_linker.cmd -Wl,-m,image.map -Wl,--rom_model -Wl,--warn_sections "-L$CGT/lib" -llibc.a -o image.out ) >> "$B/build.log" 2>&1 || ok=0
  rm -f "$B"/*.o; finish;;
mspm33c321a)
  AH="$HERE"; . "$HERE/mspm33c321a/common.sh"; HERE="$AH"
  gen "$G" aes || exit 1
  ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
  CF="$OPT $ARCH @$G/device.opt -I$G -I$HERE/mspm33c321a -I$V -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -DCPU_HZ=32000000u"
  cc1 $CF -c "$HERE/mspm33c321a/aes_main.c" -o "$B/aes_main.o"
  cc1 $CF -c "$G/ti_msp_dl_config.c" -o "$B/ti_msp_dl_config.o"
  cc1 $CF -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o "$B/startup.o"
  ( cd "$B" && "$CLANG" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" -Wl,-m,image.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o image.out ) >> "$B/build.log" 2>&1 || ok=0
  rm -f "$B"/*.o; finish;;
*) echo "board must be cc2340r5, cc2755p10, mspm0g3519, mspm0g5187 or mspm33c321a"; exit 2;;
esac
