#!/bin/bash
# libcanard v5 checks on the LP-AM13E230 with TI Arm Clang, AM13 SDK DriverLib, no RTOS. BUILD ONLY: never touches a probe or a board.
#   bash build.sh              -> out/canard.out, canard.map, build.log, size.txt
# The library is the unedited source in third-party/libcanard (no patch is needed on this chip).
# Env: OUTDIR (default out), OPT (default -Os), STACK (bytes, default 4096), and the three install folders below (macOS defaults shown).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LC="$REPO/third-party/libcanard"
OPT="${OPT:--Os}"; STACK="${STACK:-4096}"
SDK="${AM13_SDK:-/Applications/ti/am13e230x_sdk_26_01_00_03}"                          # AM13E2x SDK 26.01.00.03
CC="${TICLANG:-/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS}"   # TI Arm Clang 5.1.1.LTS
SYSCFG_PATH="${SYSCFG_PATH:-/Applications/ti/sysconfig_1.28.0}"; NODE="$SYSCFG_PATH/nodejs/node"   # SysConfig 1.28.0
for d in "$SDK" "$CC" "$SYSCFG_PATH"; do [ -d "$d" ] || { echo "missing folder: $d (set AM13_SDK, TICLANG, SYSCFG_PATH)" >&2; exit 2; }; done
CLANG="$CC/bin/tiarmclang"
B="${OUTDIR:-$HERE/out}"; G="$B/gen"; rm -rf "$B/o" "$G"; mkdir -p "$B/o" "$G"
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/libcanard.syscfg" > "$B/sysconfig.log" 2>&1 || { echo "SysConfig failed: $B/sysconfig.log"; tail -5 "$B/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp"
COMMON="$ARCH $INC -I$HERE/board -I$LC/libcanard -I$LC/lib/cavl2 -DCANARD_IFACE_COUNT=1 -DCANARD_CONFIG_HEADER=\"canard_config.h\" -g -std=gnu11 -Wall -Wextra ${EXTRA:-} -ffunction-sections -fdata-sections"
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 $COMMON -c "$G/ti_sdk_dl_config.c" -o o/ti_sdk_dl_config.o
cc1 "$OPT" $COMMON -c "$LC/libcanard/canard.c" -o o/canard.o
cc1 "$OPT" $COMMON -c "$HERE/board/test_core.c" -o o/test_core.o
cc1 "$OPT" $COMMON -c "$HERE/board/main.c" -o o/main.o
sed -E "s/^--stack_size=.*/--stack_size=$STACK/" "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > linker.cmd
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
if [ $ok = 1 ]; then
  "$CLANG" $ARCH o/*.o $LIBS ./linker.cmd -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
    -Wl,--unused_section_elimination=on -Wl,-m,canard.map "-L$CC/lib" -llibc.a -o canard.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' canard.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
FL=$(grep -E '^ +FLASH_BANK0 ' canard.map | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' canard.map | awk '{print $4}'); RC=$(grep -E '^ +RAM_C ' canard.map | awk '{print $4}')
echo "am13e230 libcanard opt=$OPT flash_used=$((16#$FL)) ram_s_used=$((16#$RS)) ram_c_used=$((16#${RC:-0})) stack_bytes=$STACK" | tee size.txt
"$CC/bin/tiarmsize" canard.out | tee -a size.txt
echo "warnings: $(grep -c 'warning:' build.log)"
echo "built $B/canard.out"
