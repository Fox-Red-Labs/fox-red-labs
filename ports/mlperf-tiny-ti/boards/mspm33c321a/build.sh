#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build one MLPerf Tiny model image for the LP-MSPM33C321A: the benchmark layer (src/th_tflm.cc) over TFLite Micro
# (third-party/tflite-micro) with reference or CMSIS-NN kernels (third-party/cmsis-nn), TI Arm Clang, MSPM33 SDK DriverLib.
# BUILD ONLY: never touches a probe or a board.
#   ports/mlperf-tiny-ti/boards/mspm33c321a/build.sh <kws|ad|ic|vww> <ref|cmsis> [arena bytes]   -> $OUT/<model>-<kernels>/<model>-<kernels>.out and .map
# Env: OUT (default ports/mlperf-tiny-ti/out-work/m33), OPT (default -Os), JOBS (default 6, at most 6), STACK (default 4096), HEAP (default 2048).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$P/../.." && pwd)"
M="$1"; KS="$2"
case $M in
  kws) ID=1; ARENA_DEF=23040; IN=490;   VER=EE_MODEL_VERSION_KWS01; MODEL=third-party/mlperf-tiny/kws/trained_models/kws_ref_model.tflite;;
  ad)  ID=2; ARENA_DEF=4096;  IN=2560;  VER=EE_MODEL_VERSION_AD01;  MODEL=third-party/mlperf-tiny/benchmark/training/anomaly_detection/trained_models/ad01_int8.tflite;;
  ic)  ID=3; ARENA_DEF=55296; IN=3072;  VER=EE_MODEL_VERSION_IC01;  MODEL=third-party/mlperf-tiny/benchmark/training/image_classification/trained_models/pretrainedResnet_quant.tflite;;
  vww) ID=4; ARENA_DEF=114688; IN=27648; VER=EE_MODEL_VERSION_VWW01; MODEL=third-party/mlperf-tiny/benchmark/training/visual_wake_words/trained_models/vww_96_int8.tflite;;
  *) echo "model? kws|ad|ic|vww"; exit 1;;
esac
case $KS in ref|cmsis) ;; *) echo "kernels? ref|cmsis"; exit 1;; esac
ARENA="${3:-$ARENA_DEF}"; OPT="${OPT:--Os}"; JOBS="${JOBS:-6}"; [ "$JOBS" -gt 6 ] && JOBS=6
STACK="${STACK:-4096}"; HEAP="${HEAP:-2048}"
T="$REPO/third-party/tflite-micro"; N="$REPO/third-party/cmsis-nn"; K="$T/tensorflow/lite/micro/kernels"; ML="$REPO/third-party/mlperf-tiny"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK="$(tp mspm33_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG="$(tp sysconfig --version 1.28.0)" || exit 2
OUT="${OUT:-$P/out-work/m33}"; G="$OUT/gen"; OBJ="$OUT/obj-$KS"; IMG="$OUT/$M-$KS"
mkdir -p "$G" "$OBJ" "$IMG"
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
CLANG="$CC/bin/tiarmclang"
# 1. SysConfig (clock, UART, LEDs), once
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/mlperf.syscfg" "$G/mlperf.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/mlperf.syscfg" "$G/"
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/mlperf.syscfg" > "$OUT/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$OUT/sysconfig.log"; exit 1; }
fi
# 2. library sources (the same lists as ports/mlperf-tiny-tflm/build.sh)
CORE="arena_allocator/non_persistent_arena_buffer_allocator.cc arena_allocator/persistent_arena_buffer_allocator.cc arena_allocator/single_arena_buffer_allocator.cc flatbuffer_conversions.cc flatbuffer_utils.cc memory_helpers.cc memory_planner/greedy_memory_planner.cc memory_planner/linear_memory_planner.cc micro_allocation_info.cc micro_allocator.cc micro_common.cc micro_context.cc micro_interpreter.cc micro_interpreter_context.cc micro_interpreter_graph.cc micro_log.cc micro_op_resolver.cc micro_resource_variable.cc micro_time.cc micro_utils.cc system_setup.cc"
SRC=""; for f in $CORE; do SRC="$SRC $T/tensorflow/lite/micro/$f"; done
for f in internal/common.cc internal/portable_tensor_utils.cc internal/quantization_util.cc internal/tensor_ctypes.cc kernel_util.cc add_common.cc conv_common.cc depthwise_conv_common.cc fully_connected_common.cc pooling_common.cc reshape.cc reshape_common.cc softmax_common.cc; do SRC="$SRC $K/$f"; done
INC="-I$T -I$T/third_party/flatbuffers/include -I$T/third_party/kissfft"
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
CXX="$CLANG $ARCH $OPT -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections -w $INC $DEF"
CCC="$CLANG $ARCH $OPT -std=gnu11 -ffunction-sections -fdata-sections -w $INC $DEF"
: > "$OUT/build-$KS.log"; cmds="$OUT/cmds-$KS.txt"; : > "$cmds"
for s in $SRC; do o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] || echo "$CXX -c $s -o $o" >> "$cmds"; done
for s in $NNSRC; do o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] || echo "$CCC -c $s -o $o" >> "$cmds"; done
if [ -s "$cmds" ]; then
  LOAD=$(sysctl -n vm.loadavg | awk '{print int($2)}'); [ "$LOAD" -gt 30 ] && { echo "Mac busy (load $LOAD): not compiling"; exit 3; }
  python3 -I - "$cmds" "$JOBS" >> "$OUT/build-$KS.log" 2>&1 <<'PY'
import sys, subprocess, concurrent.futures as cf
cmds = [l for l in open(sys.argv[1]).read().splitlines() if l.strip()]
def run(c):
    r = subprocess.run(c, shell=True, capture_output=True, text=True); return r.stdout + r.stderr
with cf.ThreadPoolExecutor(int(sys.argv[2])) as ex:
    for out in ex.map(run, cmds): sys.stdout.write(out)
PY
fi
# 3. the app: benchmark layer, model blob, the runner's API file (compiled as C, as the host build does), port, SysConfig output, startup
python3 -I "$REPO/ports/mlperf-tiny-tflm/host/blob.py" "$REPO/$MODEL" "$IMG/model.cc"
D="-DMLP_MODEL=$ID -DMLP_ARENA_BYTES=$ARENA -DMAX_DB_INPUT_SIZE=$IN -DTH_MODEL_VERSION=$VER"
SI="-I$G -I$SDK/source -I$SDK/source/third_party/CMSIS/Core/Include"
APPF="$ARCH $OPT -w -ffunction-sections -fdata-sections -gdwarf-3"
b() { echo "$*" >> "$OUT/build-$KS.log"; "$@" >> "$OUT/build-$KS.log" 2>&1 || { echo "COMPILE FAILED: $*" | cut -c1-200; tail -15 "$OUT/build-$KS.log"; exit 1; }; }
b $CLANG $APPF -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics $INC $DEF $D -I"$ML" -I"$P/src" -c "$P/src/th_tflm.cc" -o "$IMG/th_tflm.o"
b $CLANG $APPF -std=c++17 -c "$IMG/model.cc" -o "$IMG/model.o"
b $CLANG $APPF -std=gnu11 $D -Dnullptr=NULL -I"$ML" -x c -c "$ML/api/internally_implemented.cpp" -o "$IMG/api.o"
b $CLANG $APPF -std=gnu11 "@$G/device.opt" $SI -I"$P/src" -I"$HERE" -c "$HERE/port.c" -o "$IMG/port.o"
b $CLANG $APPF -std=gnu11 "@$G/device.opt" $SI -c "$G/ti_msp_dl_config.c" -o "$IMG/ti_msp_dl_config.o"
b $CLANG $APPF -std=gnu11 "@$G/device.opt" $SI -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o "$IMG/startup.o"
if grep -E "error" "$OUT/build-$KS.log" | head -3 | grep -q .; then echo "LIBRARY BUILD ERRORS"; grep -E "error" "$OUT/build-$KS.log" | head -10; exit 1; fi
# 4. link: the SysConfig linker file as a plain argument (never -T), with our stack and heap sizes; the heap is set here because SysConfig rewrites the file
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/; s/^--heap_size=[0-9]+/--heap_size=$HEAP/" "$G/device_linker.cmd" > "$IMG/linker.cmd"
"$CLANG" $ARCH -Wl,-u,_c_int00 "$IMG"/*.o "$OBJ"/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$IMG/linker.cmd" \
  -Wl,-m,"$IMG/$M-$KS.map" -Wl,--rom_model -Wl,--warn_sections -Wl,--diag_suppress=10063 "-L$CC/lib" -llibc.a -llibc++.a -llibc++abi.a -o "$IMG/$M-$KS.out" > "$IMG/link.log" 2>&1 \
  || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit" "$IMG/link.log" | head -20; exit 1; }
MAP="$IMG/$M-$KS.map"
# 5. nothing may sit in the boot configuration or any other non-main area; main flash starts at 0x10000000
MEMTAB="$(awk '/^MEMORY CONFIGURATION/{f=1;next} /^SEGMENT ALLOCATION MAP/{f=0} f && $2 ~ /^[0-9a-f]{8}$/' "$MAP")"
echo "$MEMTAB" | awk '$1!="FLASH" && $1!="SRAM" && $4!="00000000"{print "NONMAIN OR OTHER REGION USED: " $0; bad=1} END{exit bad}' || exit 1
echo "$MEMTAB" | awk '$1=="FLASH" && $2!="10000000"{print "FLASH does not start at 0x10000000: " $0; bad=1} END{exit bad}' || exit 1
FU=$((16#$(echo "$MEMTAB" | awk '$1=="FLASH"{print $4}'))); RU=$((16#$(echo "$MEMTAB" | awk '$1=="SRAM"{print $4}')))
FL=$((16#$(echo "$MEMTAB" | awk '$1=="FLASH"{print $3}')+1)); RL=$((16#$(echo "$MEMTAB" | awk '$1=="SRAM"{print $3}')+1))
# SRAM used in the map already holds data, bss (the arena is a .bss array), heap and stack
echo "$M $KS opt=$OPT flash_used=$FU ($(awk -v v=$FU 'BEGIN{printf "%.1f", v/1024}') kB) ram_used=$RU ($(awk -v v=$RU 'BEGIN{printf "%.1f", v/1024}') kB; includes stack $STACK, heap $HEAP, arena) arena=$ARENA flash_len=$FL ram_len=$RL" | tee "$IMG/size.txt"
