#!/bin/bash
# Build one MLPerf Tiny model image for the LP-AM13E230: TFLite Micro (third-party/tflite-micro) with the reference
# kernels or the CMSIS-NN kernels (third-party/cmsis-nn). BUILD ONLY: never touches a probe or a board.
#   ports/mlperf-tiny-tflm/build.sh <kws|ad|ic|vww> <ref|cmsis> <model.tflite> [arena bytes]   -> $OUT/<model>-<kernels>.out/.map
# Needs the AM13E2x SDK, TI Arm Clang and SysConfig (found by tools/frl/toolpath.py; set FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG to override).
# Env: BIG=1 (VWW: arena in 112 kB made of the 96 kB data RAM and SRAM3 moved to the data bus), SPLIT=1 (put data, bss and stack in the 32 kB code-bus RAM, leaving the 96 kB data RAM to the arena), OUT (default ./out-mlperf), OPT (default -Os; the same flag for the library and the app), JOBS (default 8).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
M="$1"; KS="$2"; TFL="$3"; ARENA="${4:-8192}"
case $M in kws) ID=1;; ad) ID=2;; ic) ID=3;; vww) ID=4;; *) echo "model?"; exit 1;; esac
OPT="${OPT:--Os}"; JOBS="${JOBS:-8}"
T="$REPO/third-party/tflite-micro"; N="$REPO/third-party/cmsis-nn"; K="$T/tensorflow/lite/micro/kernels"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds each tool the way frl does; FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG override
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
OUT="${OUT:-$PWD/out-mlperf}"; G="$OUT/gen"; OBJ="$OUT/obj-$KS"; IMG="$OUT/$M-$KS"
mkdir -p "$G" "$OBJ" "$IMG"
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
# 1. SysConfig (UART, clock, LED)
if [ ! -f "$G/ti_sdk_dl_config.h" ]; then
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/mlperf.syscfg" > "$OUT/sysconfig.log" 2>&1 || { echo "SysConfig failed"; tail -5 "$OUT/sysconfig.log"; exit 1; }
fi
SDKINC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp"
# 2. library sources
CORE="arena_allocator/non_persistent_arena_buffer_allocator.cc arena_allocator/persistent_arena_buffer_allocator.cc arena_allocator/single_arena_buffer_allocator.cc flatbuffer_conversions.cc flatbuffer_utils.cc memory_helpers.cc memory_planner/greedy_memory_planner.cc memory_planner/linear_memory_planner.cc micro_allocation_info.cc micro_allocator.cc micro_common.cc micro_context.cc micro_interpreter.cc micro_interpreter_context.cc micro_interpreter_graph.cc micro_log.cc micro_op_resolver.cc micro_resource_variable.cc micro_time.cc micro_utils.cc system_setup.cc"
SRC=""; for f in $CORE; do SRC="$SRC $T/tensorflow/lite/micro/$f"; done
for f in internal/common.cc internal/portable_tensor_utils.cc internal/quantization_util.cc internal/tensor_ctypes.cc kernel_util.cc add_common.cc conv_common.cc depthwise_conv_common.cc fully_connected_common.cc pooling_common.cc reshape.cc reshape_common.cc softmax_common.cc; do SRC="$SRC $K/$f"; done
INC="-I$T -I$T/third_party/flatbuffers/include -I$T/third_party/kissfft"; APPINC="$INC"
DEF="-DTF_LITE_STATIC_MEMORY -DTF_LITE_STRIP_ERROR_STRINGS -DNDEBUG"
if [ "$KS" = cmsis ]; then
  for f in add conv depthwise_conv fully_connected pooling softmax; do SRC="$SRC $N/tensorflow/lite/micro/kernels/cmsis_nn/$f.cc"; done
  NNSRC=$(find "$N/third_party/cmsis_nn/Source" -name '*.c' | sort)
  INC="$INC -I$N/third_party/cmsis_nn -I$N/third_party/cmsis_nn/Include -I$N/third_party/cmsis/CMSIS/Core/Include"
  DEF="$DEF -DCMSIS_NN -DARM_NN_ENABLE_F16=0 -DARM_NN_ENABLE_F32=0"
else
  for f in add conv depthwise_conv fully_connected pooling softmax; do SRC="$SRC $K/$f.cc"; done
  NNSRC=""
fi
CXX="$CC/bin/tiarmclang $ARCH $OPT -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections -w $INC $DEF"
CCC="$CC/bin/tiarmclang $ARCH $OPT -std=gnu11 -ffunction-sections -fdata-sections -w $INC $DEF"
: > "$OUT/build-$KS.log"
cmds="$OUT/cmds-$KS.txt"; : > "$cmds"
for s in $SRC; do o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] || echo "$CXX -c $s -o $o" >> "$cmds"; done
for s in $NNSRC; do o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] || echo "$CCC -c $s -o $o" >> "$cmds"; done
if [ -s "$cmds" ]; then python3 -I - "$cmds" "$JOBS" >> "$OUT/build-$KS.log" 2>&1 <<'PY'
import sys, subprocess, concurrent.futures as cf
cmds = [l for l in open(sys.argv[1]).read().splitlines() if l.strip()]
def run(c):
    r = subprocess.run(c, shell=True, capture_output=True, text=True); return r.stdout + r.stderr
with cf.ThreadPoolExecutor(int(sys.argv[2])) as ex:
    for out in ex.map(run, cmds): sys.stdout.write(out)
PY
fi
# 3. app: main, model blob, SysConfig output
python3 -I "$HERE/host/blob.py" "$TFL" "$IMG/model.cc"
APPF="$ARCH $OPT -w -ffunction-sections -fdata-sections -DMODEL_ID=$ID -DARENA_BYTES=$ARENA $( [ "$KS" = cmsis ] && echo -DCMSIS_NN ) $( [ "${BIG:-0}" = 1 ] && echo -DSRAM3_SBUS )"
APPXX="$CC/bin/tiarmclang $APPF -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics $APPINC $DEF $SDKINC"
$APPXX -c "$HERE/board/main.cc" -o "$IMG/main.o" >> "$OUT/build-$KS.log" 2>&1 || { echo "main.cc failed"; tail -20 "$OUT/build-$KS.log"; exit 1; }
$CC/bin/tiarmclang $APPF -std=c++17 -c "$IMG/model.cc" -o "$IMG/model.o" >> "$OUT/build-$KS.log" 2>&1 || { echo "model failed"; exit 1; }
for f in "$G"/*.c; do $CC/bin/tiarmclang $APPF -std=gnu11 $SDKINC -c "$f" -o "$IMG/$(basename "${f%.c}").o" >> "$OUT/build-$KS.log" 2>&1 || { echo "syscfg c failed"; tail -10 "$OUT/build-$KS.log"; exit 1; }; done
if grep -E "error" "$OUT/build-$KS.log" | head -5 | grep -q .; then echo "LIBRARY BUILD ERRORS"; grep -E "error" "$OUT/build-$KS.log" | head -10; exit 1; fi
# 4. link: SDK linker file with rodata allowed in both flash banks and the arena in RAM_S
# one 512 kB flash region (the two 256 kB banks are adjacent), so a model larger than a bank links; the arena gets its own section
sed -E "s/^--stack_size=.*/--stack_size=4096/; s/^--heap_size=.*/--heap_size=512/; s#^( *FLASH_BANK0 *: ORIGIN = 0x00000000 , LENGTH = )0x40000#\\10x80000#; /^ *FLASH_BANK1 *:/d; s#FLASH_BANK0 \\| FLASH_BANK1#FLASH_BANK0#; s#^( *\\.rodata +: > FLASH_BANK0.*)#\\1\n    .tflm_arena   : type = NOLOAD, > RAM_S#" "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > "$IMG/linker.cmd"
# BIG=1: the 32 kB SRAM3 block is switched to the data bus by main() so one arena can use 112 kB (data, bss and stack stay in the first 16 kB)
if [ "${BIG:-0}" = 1 ]; then sed -i '' -E 's#^( *RAM_S +: ORIGIN = 0x20000000 , LENGTH = )0x18000#\10x4000\n    RAM_A           : ORIGIN = 0x20004000 , LENGTH = 0x1C000#; s#(\.tflm_arena +: type = NOLOAD, > )RAM_S#\1RAM_A#' "$IMG/linker.cmd"; fi
# SPLIT=1: data, bss, stack and heap go to the 32 kB code-bus RAM so the whole 96 kB data RAM is left for the arena
if [ "${SPLIT:-0}" = 1 ]; then sed -i '' -E 's#^( *\.(data|bss|sysmem|stack|vtable) +): > RAM_S#\1: > RAM_C#' "$IMG/linker.cmd"; fi
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
"$CC/bin/tiarmclang" $ARCH "$IMG"/*.o "$OBJ"/*.o $LIBS "$IMG/linker.cmd" -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
  -Wl,--unused_section_elimination=on -Wl,-m,"$IMG/$M-$KS.map" "-L$CC/lib" -llibc.a -llibc++.a -llibc++abi.a -o "$IMG/$M-$KS.out" > "$IMG/link.log" 2>&1 \
  || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit" "$IMG/link.log" | head -20; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' "$IMG/$M-$KS.map" | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
F0=$(grep -E '^ +FLASH_BANK0 ' "$IMG/$M-$KS.map" | awk '{print $4}'); F1=0; RS=$(grep -E '^ +RAM_S ' "$IMG/$M-$KS.map" | awk '{print $4}')
echo "$M $KS opt=$OPT flash_used=$((16#$F0 + 16#$F1)) ram_s_used=$((16#$RS)) arena=$ARENA" | tee "$IMG/size.txt"
