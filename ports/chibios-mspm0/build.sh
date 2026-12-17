#!/bin/bash
# ChibiOS/RT 21.11.5 on the LP-MSPM0G5187 (Cortex-M0+, 80 MHz, 128 kB flash, 32 kB RAM) with TI Arm Clang and the MSPM0 SDK DriverLib. BUILD ONLY: never touches a probe or a board.
#   bash build.sh [rt|hal|usb|hid]      -> out/<stage>/chibios.out, chibios.map, build.log, size.txt   (default rt)
# Env: OPT (default -O2), LINKOPT (e.g. -flto), OUTDIR, STACK (main stack bytes, default 1024), HEAP (CH_CFG_MEMCORE_SIZE override).
set -u
STAGE="${1:-rt}"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CB="$REPO/third-party/chibios"; PORT="$HERE/chibios-port"
OPT="${OPT:--O2}"
TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"; SYSCFG_TOOL="${SYSCFG_TOOL:-/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh}"
[ -x "$SYSCFG_TOOL" ] || { echo "SysConfig not found: set SYSCFG_TOOL" >&2; exit 2; }
case "$STAGE" in
  rt)  MAIN="$HERE/board/main_rt.c";  SYSCFG="$HERE/board/chibios_g5187.syscfg"; USB=0;;
  hal) MAIN="$HERE/board/main_hal.c"; SYSCFG="$HERE/board/chibios_g5187.syscfg"; USB=0;;
  hid) MAIN="$HERE/board/main_hid.c"; SYSCFG="$HERE/board/chibios_usb_g5187.syscfg"; USB=1;;
  eeprom) MAIN="$HERE/board/main_eeprom.c"; SYSCFG="$HERE/board/chibios_g5187.syscfg"; USB=0;;
  usb) MAIN="$HERE/board/main_usb.c"; SYSCFG="$HERE/board/chibios_usb_g5187.syscfg"; USB=1;;
  *) echo "stage rt, hal, eeprom, usb or hid" >&2; exit 2;;
esac
B="${OUTDIR:-$HERE/out}/$STAGE"; G="$B/gen"; rm -rf "$B/o"; mkdir -p "$B/o" "$G"
if ! cmp -s "$SYSCFG" "$G/$(basename "$SYSCFG")" || [ ! -f "$G/ti_msp_dl_config.c" ]; then
  rm -rf "$G"; mkdir -p "$G"; cp "$SYSCFG" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$SYSCFG" > "$G/sysconfig.log" 2>&1 \
    || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
SDKINC="-I$G -I$SDK/source -I$SDK/source/ti/devices/msp -I$SDK/source/third_party/CMSIS/Core/Include"
CBINC="-I$HERE/board -I$PORT/os/common/startup/ARMCMx/devices/MSPM0G518X -I$PORT/os/hal/ports/TI/MSPM0 \
 -I$CB/os/common/portability/GCC -I$CB/os/common/ports/ARM-common -I$CB/os/common/ports/ARMv6-M -I$CB/os/common/oop/include \
 -I$CB/os/rt/include -I$CB/os/oslib/include -I$CB/os/hal/include -I$CB/os/hal/osal/rt-nil -I$CB/os/hal/ports/common/ARMCMx \
 -I$CB/os/hal/lib/streams -I$CB/os/license -I$CB/os/test/include -I$CB/test/rt/source/test"
EXTRA="${EXTRA_DEFS:-}"; [ $USB = 1 ] && EXTRA="$EXTRA -DHAL_USE_USB=TRUE -DHAL_USE_SERIAL_USB=TRUE -DMSPM0_USB_USE_USB0=TRUE"; [ "$STAGE" = eeprom ] && EXTRA="$EXTRA -DCORTEX_ALTERNATE_SWITCH=TRUE"; [ -n "${HEAP:-}" ] && EXTRA="$EXTRA -DCH_CFG_MEMCORE_SIZE=$HEAP"
FLAGS="$ARCH -march=thumbv6m @$G/device.opt $SDKINC $CBINC -DTEST_USE_CFG_FILE $EXTRA -g -std=gnu11 -Wall -Wno-unused-parameter -fomit-frame-pointer -ffunction-sections -fdata-sections"
SRCS="$CB/os/rt/src/*.c $CB/os/oslib/src/*.c $CB/os/common/ports/ARMv6-M/chcore.c $CB/os/hal/osal/rt-nil/osal.c \
 $CB/os/hal/src/hal.c $CB/os/hal/src/hal_pal.c $CB/os/hal/src/hal_serial.c $CB/os/hal/src/hal_buffered_serial.c $CB/os/hal/src/hal_queues.c \
 $CB/os/hal/src/hal_st.c $CB/os/hal/src/hal_buffers.c $CB/os/hal/ports/common/ARMCMx/nvic.c $CB/os/hal/lib/streams/chprintf.c \
 $PORT/os/hal/ports/TI/MSPM0/hal_lld.c $PORT/os/hal/ports/TI/MSPM0/hal_pal_lld.c $PORT/os/hal/ports/TI/MSPM0/hal_serial_lld.c \
 $CB/os/test/src/ch_test.c $CB/os/test/src/ch_test_printf.c $CB/test/rt/source/test/*.c $G/ti_msp_dl_config.c \
 $SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c $HERE/board/board.c $MAIN"
[ "$STAGE" = eeprom ] && SRCS="$SRCS $HERE/board/eeprom_flash.c"
if [ $USB = 1 ]; then
  SRCS="$SRCS $CB/os/hal/src/hal_usb.c $CB/os/hal/src/hal_serial_usb.c $PORT/os/hal/ports/TI/MSPM0/hal_usb_lld.c"
fi
cd "$B"; : > build.log; ok=1
for s in $SRCS; do
  o="o/$(basename "${s%.c}").o"
  echo "$CLANG $OPT $FLAGS -c $s -o $o" >> build.log
  "$CLANG" $OPT $FLAGS -c "$s" -o "$o" >> build.log 2>&1 || { ok=0; echo "FAILED $s" >> build.log; }
done
echo "$CLANG chcoreasm.S" >> build.log
"$CLANG" $ARCH -march=thumbv6m @$G/device.opt $SDKINC $CBINC $EXTRA -c "$CB/os/common/ports/ARMv6-M/compilers/GCC/chcoreasm.S" -o o/chcoreasm.o >> build.log 2>&1 || { ok=0; echo "FAILED chcoreasm.S" >> build.log; }
sed -E "s/^--stack_size=[0-9]+/--stack_size=${STACK:-1024}/; s/^--heap_size=.*/--heap_size=0x0/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" $ARCH ${LINKOPT:-} -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,chibios.map -Wl,--rom_model -Wl,--warn_sections -Wl,--reread_libs "-L$CC/lib" -llibc.a -o chibios.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED (see $B/build.log)"; grep -E "error|undefined|overflow|does not fit|FAILED" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' chibios.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmsize" chibios.out | tee size.txt
echo "chibios-$STAGE opt=$OPT stack=${STACK:-1024}" >> size.txt
echo "warnings: $(grep -c 'warning:' build.log)"
echo "built $B/chibios.out"
