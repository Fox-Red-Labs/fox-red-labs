#!/bin/bash
# Build the DFU bootloader and the application for the LP-MSPM0G5187. BUILD ONLY: never touches a probe or a board.
#   ports/usb-dfu-g5187/build.sh boot            -> out/boot/boot.out, boot.bin
#   APP_VERSION=1 ports/usb-dfu-g5187/build.sh app  -> out/app-v1/app.out, app.bin
# The stack is third-party/tinyusb, unedited; the MSPM0 patch and the board file come from ports/tinyusb and are
# applied to a copy in out/. Env: OPT (default -Os).
set -u
WHAT="${1:-boot}"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; TU="$REPO/third-party/tinyusb"; TP="$REPO/ports/tinyusb"
OPT="${OPT:--Os}"; VER="${APP_VERSION:-1}"
# TAG and SYSCFG select a variant (used for the "does not enumerate" experiments): out/app-<TAG>/ and another SysConfig file
TAG="${TAG:-v$VER}"; SYSCFG="${SYSCFG:-$HERE/board/$WHAT.syscfg}"
case "$WHAT" in boot) OUT="$HERE/out/boot"; DEFS=(-DFRL_BOOT); FL_ORG=0x00000000; FL_LEN=0x00004000;;
                app)  OUT="$HERE/out/app-$TAG"; DEFS=(-DAPP_VERSION="$VER"); FL_ORG=0x00004000; FL_LEN=0x0001BC00;;
                *) echo "usage: build.sh boot|app" >&2; exit 2;; esac
DEFS+=(${EXTRA_DEFS:-})
TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL="${SYSCFG_TOOL:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
[ -x "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG_TOOL" >&2; exit 2; }
B="$OUT"; G="$OUT/gen"; W="$OUT/tusb"; rm -rf "$B"; mkdir -p "$B/o" "$G" "$W"
cp -R "$TU/src" "$W/src"; cp -R "$TU/hw" "$W/hw"; mkdir -p "$W/examples"; cp -R "$TU/examples" "$W/examples/" 2>/dev/null
( cd "$W" && patch -p1 -s < "$TP/patches/musb-mspm0g518x.patch" ) || { echo "PATCH FAILED"; exit 1; }
cp "$SYSCFG" "$G/$WHAT.syscfg"
"$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/$WHAT.syscfg" > "$G/sysconfig.log" 2>&1 \
  || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
COMMON=($ARCH -march=thumbv6m "@$G/device.opt" -DCFG_TUSB_MCU=OPT_MCU_MSPM0G518X "${DEFS[@]}" -I"$G" -I"$HERE/board" -I"$W/src" -I"$W/hw" \
  "-I$SDK/source" "-I$SDK/source/ti/devices/msp" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -Wall -Wno-unused-function -ffunction-sections -fdata-sections -fno-strict-aliasing)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" -c "$TP/board/board.c" -o o/board.o
if [ "$WHAT" = boot ]; then CLS="$W/src/class/dfu/dfu_device.c"; MAIN="$HERE/board/boot_main.c"; else CLS="$W/src/class/dfu/dfu_rt_device.c"; MAIN="$HERE/board/app_main.c"; fi
for f in "$W/src/tusb.c" "$W/src/common/tusb_fifo.c" "$W/src/device/usbd.c" "$W/src/device/usbd_control.c" "$W/src/portable/mentor/musb/dcd_musb.c" \
         "$CLS" "$MAIN" "$HERE/board/usb_desc.c"; do
  [ -f "$f" ] && cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o"
done
# linker file: bootloader in the first 16 kB, application above it; the last 16 bytes of RAM stay out of the linker's RAM
sed -E "s/^--stack_size=[0-9]+/--stack_size=1024/; s/(FLASH +\(RX\) +: origin = )0x00000000, length = 0x00020000/\1$FL_ORG, length = $FL_LEN/; s/(SRAM +\(RWX\) +: origin = 0x20200000, length = )0x00008000/\10x00007FF0/; s/^( *\.intvecs: +> )0x00000000/\1$FL_ORG/" "$G/device_linker.cmd" > linker.cmd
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
