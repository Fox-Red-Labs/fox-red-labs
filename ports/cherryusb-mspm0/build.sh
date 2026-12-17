#!/bin/bash
# Build the CherryUSB CDC ACM + HID composite device for the LP-MSPM0G5187 (Cortex-M0+, 80 MHz, 128 kB flash, 32 kB RAM)
# with TI Arm Clang and the MSPM0 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
#   ports/cherryusb-mspm0/build.sh   -> out/cherryusb.out, cherryusb.map, build.log, size.txt
# Env: OPT (default -Os), RX_BUF (OUT transfer size, default 64), TX_CHUNK (IN transfer size, default 64), OUT (output folder).
# The stack is third-party/cherryusb, unedited; the glue (port/musb/usb_glue_mspm0.c) is ours.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CU="$REPO/third-party/cherryusb"
OPT="${OPT:--Os}"; OUT="${OUT:-$HERE/out}"
TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL="${SYSCFG_TOOL:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
[ -x "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG_TOOL" >&2; exit 2; }
B="$OUT"; G="$OUT/gen"; mkdir -p "$B" "$G"; rm -rf "$B/o"; mkdir -p "$B/o"
if ! cmp -s "$HERE/board/cherryusb_g5187.syscfg" "$G/cherryusb_g5187.syscfg" || [ ! -f "$G/ti_msp_dl_config.c" ]; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/board/cherryusb_g5187.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/cherryusb_g5187.syscfg" > "$G/sysconfig.log" 2>&1 \
    || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
COMMON=($ARCH -march=thumbv6m "@$G/device.opt" -DRX_BUF="${RX_BUF:-64}" -DTX_CHUNK="${TX_CHUNK:-64}" -I"$G" -I"$HERE/board" \
  -I"$CU/core" -I"$CU/common" -I"$CU/class/cdc" -I"$CU/class/hid" -I"$CU/port/musb" \
  "-I$SDK/source" "-I$SDK/source/ti/devices/msp" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -Wall -Wno-unused-function -ffunction-sections -fdata-sections)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c" -o o/startup.o
for f in "$CU/core/usbd_core.c" "$CU/class/cdc/usbd_cdc_acm.c" "$CU/class/hid/usbd_hid.c" "$CU/port/musb/usb_dc_musb.c" \
         "$HERE/port/musb/usb_glue_mspm0.c" "$HERE/board/app_main.c"; do
  cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o"
done
sed -E "s/^--stack_size=[0-9]+/--stack_size=${STACK:-1024}/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,cherryusb.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o cherryusb.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' cherryusb.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmsize" cherryusb.out | tee size.txt
echo "opt=$OPT rx_buf=${RX_BUF:-64} tx_chunk=${TX_CHUNK:-64}" >> size.txt
rm -rf o; echo "built $B/cherryusb.out"
