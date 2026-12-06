#!/bin/bash
# Build grblHAL (core tag 20250518, third-party/grblhal-core) with the AM13E230 driver in board/ for the LP-AM13E230.
# BUILD ONLY: never touches a probe or a board.
#   ports/grblhal/build.sh        -> $OUT/grblhal.out, grblhal.map, size.txt   (OUT default ./out-grblhal)
# Env: OPT (default -Os), HEAP (bytes, default 16384), STACK (bytes, default 6144).
# Licence: GPL-3.0, as the grblHAL core (third-party/grblhal-core/COPYING).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CORE="$REPO/third-party/grblhal-core"
OPT="${OPT:--Os}"; HEAP="${HEAP:-16384}"; STACK="${STACK:-6144}"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds each tool the way frl does; FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG override
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
OUT="${OUT:-$PWD/out-grblhal}"; G="$OUT/gen"; O="$OUT/o"; INCROOT="$OUT/inc"
rm -rf "$O" "$G" "$INCROOT"; mkdir -p "$O" "$G" "$INCROOT"
ln -s "$CORE" "$INCROOT/grbl"          # grblHAL drivers include the core as "grbl/..."
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/grblhal.syscfg" > "$OUT/sysconfig.log" 2>&1 || { echo "SysConfig failed: $OUT/sysconfig.log"; tail -5 "$OUT/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp -I$INCROOT -I$HERE/board"
CORE_SRC="grbllib coolant_control crossbar crc nvs_buffer gcode machine_limits messages modbus modbus_rtu motion_control my_plugin nuts_bolts override planner protocol report settings sleep spindle_control state_machine stream stream_file stream_passthru stepper stepper2 strutils system tool_change alarms errors ngc_params ngc_expr ngc_flowctrl regex ioports vfs canbus pid probe"
cd "$OUT"; : > build.log; ok=1
cc1() { echo "$CC/bin/tiarmclang $*" >> build.log; "$CC/bin/tiarmclang" "$@" >> build.log 2>&1 || ok=0; }
for f in $CORE_SRC; do [ -f "$CORE/$f.c" ] && cc1 $OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections $INC -c "$CORE/$f.c" -o "$O/core_$f.o"; done
for f in "$HERE"/board/*.c "$G"/*.c; do cc1 $OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections $INC -c "$f" -o "$O/$(basename "${f%.c}").o"; done
sed -E "s/^--stack_size=.*/--stack_size=$STACK/; s/^--heap_size=.*/--heap_size=$HEAP/" "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > linker.cmd
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
if [ $ok = 1 ]; then
  "$CC/bin/tiarmclang" $ARCH "$O"/*.o $LIBS ./linker.cmd -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
    -Wl,--unused_section_elimination=on -Wl,-m,grblhal.map "-L$CC/lib" -llibc.a -o grblhal.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' grblhal.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
FL=$(grep -E '^ +FLASH_BANK0 ' grblhal.map | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' grblhal.map | awk '{print $4}')
echo "am13e230 grblhal opt=$OPT flash_used=$((16#$FL)) ram_s_used=$((16#$RS)) heap_bytes=$HEAP stack_bytes=$STACK" | tee size.txt
echo "built $OUT/grblhal.out"
