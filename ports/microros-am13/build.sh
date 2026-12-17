#!/bin/bash
# micro-ROS (rclc, ROS 2 Jazzy) node on the LP-AM13E230 with arm-none-eabi GCC and the AM13 SDK's GCC libraries. BUILD ONLY: never touches a probe or a board.
#   bash build.sh        -> out/microros.elf, microros.map, build.log, size.txt
# Needs libmicroros.a and its headers: bash host/build_lib.sh puts them in LIBDIR (default: out/lib). Env: OUTDIR, LIBDIR, OPT (default -Os), GCCBIN, AM13_SDK, SYSCFG_PATH.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
OPT="${OPT:--Os}"
SDK="${AM13_SDK:-/Applications/ti/am13e230x_sdk_26_01_00_03}"
GCCBIN="${GCCBIN:-/opt/ST/STM32CubeCLT_1.22.0/GNU-tools-for-STM32/bin}"
SYSCFG_PATH="${SYSCFG_PATH:-/Applications/ti/sysconfig_1.28.0}"; NODE="$SYSCFG_PATH/nodejs/node"
B="${OUTDIR:-$HERE/out}"; LIB="${LIBDIR:-$B/lib}/libmicroros"
for d in "$SDK" "$GCCBIN" "$SYSCFG_PATH" "$LIB"; do [ -d "$d" ] || { echo "missing folder: $d (see host/build_lib.sh for the library)" >&2; exit 2; }; done
CC="$GCCBIN/arm-none-eabi-gcc"; G="$B/gen"; rm -rf "$B/o" "$G"; mkdir -p "$B/o" "$G"
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/microros.syscfg" > "$B/sysconfig.log" 2>&1 || { echo "SysConfig failed: $B/sysconfig.log"; tail -5 "$B/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_gcc_arm -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp -I$LIB/microros_include"
COMMON="$ARCH $INC -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -ffunction-sections -fdata-sections"
cd "$B"; : > build.log; ok=1
cc1() { echo "$CC $*" >> build.log; "$CC" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 $COMMON -c "$G/ti_sdk_dl_config.c" -o o/ti_sdk_dl_config.o
cc1 "$OPT" $COMMON -c "$HERE/board/main.c" -o o/main.o
L="$SDK/build/am13e230x/lib/Release"
LIBS="$L/libti_sdk_cfg_default_m33_gcc_arm.a $L/libarch_ti_sdk_cfg_default_m33_gcc_arm.a $L/libdriverlib_ti_sdk_cfg_default_m33_gcc_arm.a $L/libutils_nortos_ti_sdk_cfg_default_m33_gcc_arm.a $L/libam13e230x_m33_gcc_arm.a"
if [ $ok = 1 ]; then
  echo "link" >> build.log
  "$CC" $ARCH o/*.o -Wl,--start-group $LIBS "$LIB/libmicroros.a" -Wl,--end-group -T "$HERE/board/microros.ld" --specs=nano.specs --specs=nosys.specs \
    -Wl,--gc-sections -Wl,-Map,microros.map -lm -lc -lgcc -o microros.elf >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|region" build.log | head -30; exit 1; fi
"$GCCBIN/arm-none-eabi-size" microros.elf | tee size.txt
echo "warnings: $(grep -c 'warning:' build.log)"
echo "built $B/microros.elf"
