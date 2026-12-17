#!/bin/bash
# Build TinyUSB's CDC + MSC device example for the LP-MSPM0G5187 (Cortex-M0+, 80 MHz, 128 kB flash, 32 kB RAM)
# with TI Arm Clang and the MSPM0 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
#   ports/tinyusb/build.sh            -> out/cdc-msc/tusb.out (CDC + MSC, the upstream cdc_msc example), plus tusb.map, build.log, size.txt
#   CDC_ONLY=1 ports/tinyusb/build.sh -> out/cdc/tusb.out (CDC only)
# Env: OPT (default -Os). The stack is third-party/tinyusb, unedited; the MUSB patch is applied to a copy in $OUT/tusb.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; TU="$REPO/third-party/tinyusb"
OPT="${OPT:--Os}"; if [ -n "${CDC_ONLY:-}" ]; then VAR=cdc; else VAR=cdc-msc; fi; OUT="${OUT:-$HERE/out/$VAR}"
TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL="${SYSCFG_TOOL:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
[ -x "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG_TOOL" >&2; exit 2; }
B="$OUT"; G="$OUT/gen"; W="$OUT/tusb"; mkdir -p "$B" "$G"; rm -rf "$B/o" "$W"; mkdir -p "$B/o" "$W"
# 1. the stack plus the MSPM0 patch, in a build copy
cp -R "$TU/src" "$W/src"; cp -R "$TU/hw" "$W/hw"; cp -R "$TU/examples" "$W/examples"
( cd "$W" && patch -p1 -s < "$HERE/patches/musb-mspm0g518x.patch" ) || { echo "PATCH FAILED"; exit 1; }
# 2. clocks, USB, LED and SysTick from SysConfig
if ! cmp -s "$HERE/board/tusb_cdc.syscfg" "$G/tusb_cdc.syscfg" || [ ! -f "$G/ti_msp_dl_config.c" ]; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/board/tusb_cdc.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/tusb_cdc.syscfg" > "$G/sysconfig.log" 2>&1 \
    || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
EX="$W/examples/device/cdc_msc/src"
# CDC_ONLY=1: the same example with its mass-storage interface taken out of the build copy (config, descriptors, files)
MSC_SRC=("$W/src/class/msc/msc_device.c" "$EX/msc_disk.c")
# default main is board/echo_main.c (lossless echo for the host check); UPSTREAM_MAIN=1 builds upstream's main.c as it is
if [ -n "${UPSTREAM_MAIN:-}" ]; then MAIN_C="$EX/main.c"; else MAIN_C="$HERE/board/echo_main.c"; fi
# CDC_FIFO=<bytes> sets the CDC receive and transmit FIFO sizes in the build copy's config (upstream: 64 at full speed)
if [ -n "${CDC_FIFO:-}" ]; then sed -i.bak -E "s/(CFG_TUD_CDC_(RX|TX)_BUFSIZE +)\(TUD_OPT_HIGH_SPEED \? 512 : 64\)/\1$CDC_FIFO/" "$EX/tusb_config.h"; fi
if [ -n "${CDC_ONLY:-}" ]; then
  MSC_SRC=()
  python3 - "$EX" <<'PY'
import re,sys
d=sys.argv[1]
c=open(d+"/tusb_config.h").read(); c=re.sub(r"#define CFG_TUD_MSC\s+1","#define CFG_TUD_MSC              0",c); open(d+"/tusb_config.h","w").write(c)
u=open(d+"/usb_descriptors.c").read()
u=u.replace("ITF_NUM_MSC,\n","").replace("TUD_CDC_DESC_LEN + TUD_MSC_DESC_LEN","TUD_CDC_DESC_LEN")
u=re.sub(r"\n\s*TUD_MSC_DESCRIPTOR\([^\n]*\n","\n",u)
open(d+"/usb_descriptors.c","w").write(u)
PY
fi
COMMON=($ARCH -march=thumbv6m "@$G/device.opt" -DCFG_TUSB_MCU=OPT_MCU_MSPM0G518X -I"$G" -I"$HERE/board" -I"$EX" -I"$W/src" -I"$W/hw" \
  "-I$SDK/source" "-I$SDK/source/ti/devices/msp" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -Wall -Wno-unused-function -ffunction-sections -fdata-sections -fno-strict-aliasing)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" -c "$HERE/board/board.c" -o o/board.o
# register-map identity check (compile only): fails the build if an offset differs from the MUSB map
cc1 "$OPT" "${COMMON[@]}" -c "$HERE/board/regcheck.c" -o /dev/null
for f in "$W/src/tusb.c" "$W/src/common/tusb_fifo.c" "$W/src/device/usbd.c" \
         "$W/src/class/cdc/cdc_device.c" "$W/src/portable/mentor/musb/dcd_musb.c" \
         "$MAIN_C" "$EX/usb_descriptors.c" ${MSC_SRC[@]+"${MSC_SRC[@]}"}; do
  cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$(basename "${f%.c}").o"
done
sed -E "s/^--stack_size=[0-9]+/--stack_size=${STACK:-1024}/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,tusb.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o tusb.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' tusb.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmsize" tusb.out | tee size.txt
echo "opt=$OPT" >> size.txt
rm -rf o; echo "built $B/tusb.out"
