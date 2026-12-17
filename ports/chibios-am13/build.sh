#!/bin/bash
# ChibiOS/RT 21.11.5 (and a HAL port skeleton with PAL and SERIAL) on the LP-AM13E230 with TI Arm Clang, AM13 SDK DriverLib. BUILD ONLY: never touches a probe or a board.
#   bash build.sh [rt|hal]      -> out/<stage>/chibios.out, chibios.map, build.log, size.txt   (default rt)
# Env: OUTDIR (default out), OPT (default -O2), and the install folders below (macOS defaults shown).
set -u
STAGE="${1:-rt}"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CB="$REPO/third-party/chibios"; PORT="$HERE/chibios-port"
OPT="${OPT:--O2}"
SDK="${AM13_SDK:-/Applications/ti/am13e230x_sdk_26_01_00_03}"
CC="${TICLANG:-/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS}"
SYSCFG_PATH="${SYSCFG_PATH:-/Applications/ti/sysconfig_1.28.0}"; NODE="$SYSCFG_PATH/nodejs/node"
for d in "$SDK" "$CC" "$SYSCFG_PATH"; do [ -d "$d" ] || { echo "missing folder: $d (set AM13_SDK, TICLANG, SYSCFG_PATH)" >&2; exit 2; }; done
CLANG="$CC/bin/tiarmclang"
case "$STAGE" in rt) MAIN="$HERE/board/main_rt.c";; hal) MAIN="$HERE/board/main_hal.c";; *) echo "stage rt or hal" >&2; exit 2;; esac
B="${OUTDIR:-$HERE/out}/$STAGE"; G="$B/gen"; rm -rf "$B/o" "$G"; mkdir -p "$B/o" "$G"
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/chibios.syscfg" > "$B/sysconfig.log" 2>&1 || { echo "SysConfig failed: $B/sysconfig.log"; tail -5 "$B/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
SDKINC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp"
CBINC="-I$HERE/board -I$PORT/os/common/startup/ARMCMx/devices/AM13E230 -I$PORT/os/hal/ports/TI/AM13 \
 -I$CB/os/common/portability/GCC -I$CB/os/common/ports/ARM-common -I$CB/os/common/ports/ARMv8-M-ML -I$CB/os/common/oop/include \
 -I$CB/os/rt/include -I$CB/os/oslib/include -I$CB/os/hal/include -I$CB/os/hal/osal/rt-nil -I$CB/os/hal/ports/common/ARMCMx \
 -I$CB/os/hal/lib/streams -I$CB/os/license -I$CB/os/test/include -I$CB/test/rt/source/test"
FLAGS="$ARCH $SDKINC $CBINC -DTEST_USE_CFG_FILE -g -std=gnu11 -Wall -Wno-unused-parameter -fomit-frame-pointer -ffunction-sections -fdata-sections"
SRCS="$CB/os/rt/src/*.c $CB/os/oslib/src/*.c $CB/os/common/ports/ARMv8-M-ML/chcore.c $CB/os/hal/osal/rt-nil/osal.c \
 $CB/os/hal/src/hal.c $CB/os/hal/src/hal_pal.c $CB/os/hal/src/hal_serial.c $CB/os/hal/src/hal_buffered_serial.c $CB/os/hal/src/hal_queues.c \
 $CB/os/hal/src/hal_st.c $CB/os/hal/src/hal_buffers.c $CB/os/hal/ports/common/ARMCMx/nvic.c $CB/os/hal/lib/streams/chprintf.c \
 $PORT/os/hal/ports/TI/AM13/hal_lld.c $PORT/os/hal/ports/TI/AM13/hal_pal_lld.c $PORT/os/hal/ports/TI/AM13/hal_serial_lld.c \
 $CB/os/test/src/ch_test.c $CB/os/test/src/ch_test_printf.c $CB/test/rt/source/test/*.c $G/ti_sdk_dl_config.c $HERE/board/board.c $MAIN"
cd "$B"; : > build.log; ok=1
for s in $SRCS; do
  o="o/$(basename "${s%.c}").o"
  echo "$CLANG $OPT $FLAGS -c $s -o $o" >> build.log
  "$CLANG" $OPT $FLAGS -c "$s" -o "$o" >> build.log 2>&1 || { ok=0; echo "FAILED $s" >> build.log; }
done
echo "$CLANG $ARCH $FLAGS -c chcoreasm.S" >> build.log
"$CLANG" $ARCH $SDKINC $CBINC -c "$CB/os/common/ports/ARMv8-M-ML/compilers/GCC/chcoreasm.S" -o o/chcoreasm.o >> build.log 2>&1 || { ok=0; echo "FAILED chcoreasm.S" >> build.log; }
sed -E "s/^--heap_size=.*/--heap_size=0x100/" "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > linker.cmd
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
if [ $ok = 1 ]; then
  "$CLANG" $ARCH ${LINKOPT:-} o/*.o $LIBS ./linker.cmd -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
    -Wl,--unused_section_elimination=on -Wl,-m,chibios.map "-L$CC/lib" -llibc.a -o chibios.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED (see $B/build.log)"; grep -E "error|undefined|overflow|does not fit|FAILED" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' chibios.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
FL=$(grep -E '^ +FLASH_BANK0 ' chibios.map | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' chibios.map | awk '{print $4}'); RC=$(grep -E '^ +RAM_C ' chibios.map | awk '{print $4}')
echo "am13e230 chibios-$STAGE opt=$OPT flash_used=$((16#$FL)) ram_s_used=$((16#$RS)) ram_c_used=$((16#${RC:-0}))" | tee size.txt
"$CC/bin/tiarmsize" chibios.out | tee -a size.txt
echo "warnings: $(grep -c 'warning:' build.log)"
echo "built $B/chibios.out"
