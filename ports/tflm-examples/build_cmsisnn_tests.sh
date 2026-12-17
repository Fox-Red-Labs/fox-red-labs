#!/bin/bash
# Build one group of CMSIS-NN unit tests as a board image for the LP-AM13E230. BUILD ONLY: never touches a probe or a board.
#   ports/tflm-examples/build_cmsisnn_tests.sh <group>        groups are the lines of board/cmsisnn-groups.txt ("name: test_dir test_dir ...")
# The tests are Arm's own (third-party/cmsis-nn-tests: TestCases, Unity wrappers, test data, the whole CMSIS-NN Source), run with Unity 2.6.1.
# Arm's CMake and Ruby runner generator are replaced by host/gen_unity_runner.py, which writes the same kind of runner.
# Needs the AM13E2x SDK and TI Arm Clang (tools/frl/toolpath.py). Env: OUT (default ./out), OPT (default -Os), JOBS (default 4), STACK, HEAP.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
GROUP="$1"; OPT="${OPT:--Os}"; JOBS="${JOBS:-4}"; OUT="${OUT:-$PWD/out}"; STACK="${STACK:-24576}"; HEAP="${HEAP:-40960}"
D="$REPO/third-party/cmsis-nn-tests"; N="$REPO/third-party/cmsis-nn"; TC="$D/Tests/UnitTest/TestCases"
TESTS="$(grep -E "^$GROUP:" "$HERE/board/cmsisnn-groups.txt" | cut -d: -f2)"; [ -n "$TESTS" ] || { echo "no group $GROUP"; exit 1; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
mkdir -p "$OUT"; G="$OUT/gen"; OBJ="$OUT/obj-cmsisnn"; IMG="$OUT/cmsisnn-$GROUP"; BLOG="$OUT/build-cmsisnn-$GROUP.log"
mkdir -p "$G" "$OBJ" "$IMG"; : > "$BLOG"
if [ ! -f "$G/ti_sdk_dl_config.h" ]; then
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors --output "$G" "$HERE/board/tflm.syscfg" > "$OUT/sysconfig.log" 2>&1 \
  || { echo "SysConfig failed"; tail -5 "$OUT/sysconfig.log"; exit 1; }
fi
SDKINC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp"
NNINC="-I$N/third_party/cmsis_nn/Include -I$N/third_party/cmsis/CMSIS/Core/Include"
UDEF="-DUNITY_INCLUDE_CONFIG_H -DUNITY_INCLUDE_DOUBLE=0 -DUNITY_EXCLUDE_DOUBLE"
# 1. the CMSIS-NN library (every source file; the linker drops what no test calls), built once
cmds="$OUT/cmds-cmsisnn.txt"; : > "$cmds"
for s in $(find "$D/Source" -name '*.c' -not -name '*_f16*.c' -not -name '*_f32*.c' | sort); do
  o="$OBJ/$(echo "${s#$D/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] && continue
  echo "$CC/bin/tiarmclang $ARCH $OPT -std=gnu11 -ffunction-sections -fdata-sections -w $NNINC -c $s -o $o" >> "$cmds"
done
if [ -s "$cmds" ]; then python3 -I "$OUT/runcmds.py" "$cmds" "$JOBS" >> "$BLOG" 2>&1; fi
# 2. runner, test wrappers (setUp and tearDown renamed per wrapper so many tests share one image), Unity, board support
find "${IMG:?}" -maxdepth 1 -name '*.o' -delete
python3 -I "$HERE/host/gen_unity_runner.py" "$IMG/runner.cc" "$TC" $TESTS || exit 1
objs=""
cc1() { local src="$1" o="$2"; shift 2; $CC/bin/tiarmclang $ARCH $OPT -w -ffunction-sections -fdata-sections "$@" -c "$src" -o "$o" >> "$BLOG" 2>&1 || { echo "compile failed: $src"; tail -20 "$BLOG"; exit 1; }; objs="$objs $o"; }
CF="-std=gnu11 $NNINC -I$D/Unity/src -I$HERE/board $UDEF -Dprintf=ti_uart_printf"
for t in $TESTS; do for w in "$TC/$t"/Unity/unity_test_*.c; do
  cc1 "$w" "$IMG/$t-$(basename ${w%.c}).o" $CF "-DsetUp=setUp_$t" "-DtearDown=tearDown_$t"
done; done
cc1 "$D/Unity/src/unity.c" "$IMG/unity.o" $CF
cc1 "$IMG/runner.cc" "$IMG/runner.o" -std=c++17 -fno-exceptions -fno-rtti -I$D/Unity/src -I$HERE/board $UDEF $SDKINC
cc1 "$HERE/board/uart_io.cc" "$IMG/uart_io.o" -std=c++17 -fno-exceptions -fno-rtti -DUTEST -DLOG_TO_UART -DCMSISNN_TESTS -I$REPO/third-party/tflite-micro $SDKINC
for f in "$G"/*.c; do cc1 "$f" "$IMG/$(basename "${f%.c}").o" -std=gnu11 $SDKINC; done
if grep -E "error" "$BLOG" | head -5 | grep -q .; then echo "BUILD ERRORS"; grep -E "error" "$BLOG" | head -10; exit 1; fi
# 3. link: SDK linker file, flash banks joined into one 512 kB region, bigger stack and heap for the tests
sed -E "s/^--stack_size=.*/--stack_size=$STACK/; s/^--heap_size=.*/--heap_size=$HEAP/; s#^( *FLASH_BANK0 *: ORIGIN = 0x00000000 , LENGTH = )0x40000#\\10x80000#; /^ *FLASH_BANK1 *:/d; s#FLASH_BANK0 \\| FLASH_BANK1#FLASH_BANK0#" "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > "$IMG/linker.cmd"
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
"$CC/bin/tiarmclang" $ARCH $objs "$OBJ"/*.o $LIBS "$IMG/linker.cmd" -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
  -Wl,--unused_section_elimination=on -Wl,-m,"$IMG/$GROUP.map" "-L$CC/lib" -llibc.a -llibc++.a -llibc++abi.a -o "$IMG/cmsisnn-$GROUP.out" > "$IMG/link.log" 2>&1 \
  || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit|duplicate" "$IMG/link.log" | head -20; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' "$IMG/$GROUP.map" | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
F0=$(grep -E '^ +FLASH_BANK0 ' "$IMG/$GROUP.map" | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' "$IMG/$GROUP.map" | awk '{print $4}')
echo "cmsisnn-$GROUP opt=$OPT flash_used=$((16#$F0)) ram_s_used=$((16#$RS))" | tee "$IMG/size.txt"
