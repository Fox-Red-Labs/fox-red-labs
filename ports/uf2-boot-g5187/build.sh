#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build the UF2 bootloader and the test applications for the LP-MSPM0G5187. BUILD ONLY: never touches a probe or a board.
#   ports/uf2-boot-g5187/build.sh boot                          -> out/boot/boot.out, boot.bin, size.txt
#   APP_NAME=alpha REQUEST_AFTER_S=6 ports/uf2-boot-g5187/build.sh app   -> out/app-alpha/app.out, app.bin (linked at 0x4000)
# The USB stack is third-party/tinyusb, unedited; the MSPM0 patch and the board file come from ports/tinyusb and are applied to a
# copy in out/. Env: OPT (default -Oz), SYSCFG_TOOL.
set -u
WHAT="${1:-boot}"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; TU="$REPO/third-party/tinyusb"; TP="$REPO/ports/tinyusb"
OPT="${OPT:--Oz}"; NAME="${APP_NAME:-alpha}"
case "$WHAT" in boot) OUT="$HERE/out/boot"; DEFS=(-DFRL_BOOT); FL_ORG=0x00000000; FL_LEN=0x00004000;;
                app)  OUT="$HERE/out/app-$NAME"; DEFS=(-DAPP_NAME=\"$NAME\" -DREQUEST_AFTER_S="${REQUEST_AFTER_S:-0}"); FL_ORG=0x00004000; FL_LEN=0x0001BC00;;
                *) echo "usage: build.sh boot|app" >&2; exit 2;; esac
DEFS+=(${EXTRA_DEFS:-})
[ -n "${BOOT_LEN:-}" ] && [ "$WHAT" = boot ] && FL_LEN="$BOOT_LEN"
TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL="${SYSCFG_TOOL:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
[ -x "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG_TOOL" >&2; exit 2; }
B="$OUT"; G="$OUT/gen"; W="$OUT/tusb"; rm -rf "$B"; mkdir -p "$B/o" "$G" "$W"
cp "$HERE/board/$WHAT.syscfg" "$G/$WHAT.syscfg"
if [ "$WHAT" = boot ]; then
  cp -R "$TU/src" "$W/src"; cp -R "$TU/hw" "$W/hw"; mkdir -p "$W/examples"; cp -R "$TU/examples" "$W/examples/" 2>/dev/null
  ( cd "$W" && patch -p1 -s < "$TP/patches/musb-mspm0g518x.patch" ) || { echo "PATCH FAILED"; exit 1; }
fi
"$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/$WHAT.syscfg" > "$G/sysconfig.log" 2>&1 \
  || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
COMMON=($ARCH -march=thumbv6m "@$G/device.opt" -DCFG_TUSB_MCU=OPT_MCU_MSPM0G518X "${DEFS[@]}" -I"$G" -I"$HERE/board" -I"$HERE/uf2lib" -I"$W/src" -I"$W/hw" \
  "-I$SDK/source" "-I$SDK/source/ti/devices/msp" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -Wall -Wno-unused-function -ffunction-sections -fdata-sections -fno-strict-aliasing)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c" -o o/startup.o
if [ "$WHAT" = boot ]; then
  cc1 "$OPT" "${COMMON[@]}" -c "$TP/board/board.c" -o o/board.o
  for f in "$W/src/tusb.c" "$W/src/common/tusb_fifo.c" "$W/src/device/usbd.c" "$W/src/device/usbd_control.c" "$W/src/portable/mentor/musb/dcd_musb.c" \
           "$W/src/class/msc/msc_device.c" "$HERE/board/boot_main.c" "$HERE/board/usb_desc.c" "$HERE/uf2lib/uf2.c" "$HERE/uf2lib/uf2fs.c"; do
    [ -f "$f" ] && cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o"
  done
else
  cc1 "$OPT" "${COMMON[@]}" -c "$HERE/board/app_main.c" -o o/app_main.o
fi
# linker file: bootloader in the first 16 kB, application above it; the last 16 bytes of RAM stay out of the linker's RAM
sed -E "s/^--stack_size=[0-9]+/--stack_size=2048/; s/(FLASH +\(RX\) +: origin = )0x00000000, length = 0x00020000/\1$FL_ORG, length = $FL_LEN/; s/(SRAM +\(RWX\) +: origin = 0x20200000, length = )0x00008000/\10x00007FF0/; s/^( *\.intvecs: +> )0x00000000/\1$FL_ORG/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,$WHAT.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o $WHAT.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' $WHAT.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmobjcopy" -O binary $WHAT.out $WHAT.bin
"$CC/bin/tiarmsize" $WHAT.out | tee size.txt
echo "opt=$OPT bin_bytes=$(wc -c < $WHAT.bin | tr -d ' ')" >> size.txt
rm -rf o; echo "built $B/$WHAT.out"
