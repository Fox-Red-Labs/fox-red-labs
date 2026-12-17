#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Keyword spotting (the benchmark's own int8 model) on the LP-MSPM0G5187's plain Cortex-M0+ through TFLite Micro:
# the CPU baseline beside the NPU image in mspm0g5187/mlperf-tiny/firmware/. BUILD ONLY: never touches a probe or a board.
#   ports/mlperf-tiny-ti/boards/mspm0g5187/build.sh <ref|cmsis> [arena bytes]     -> $OUT/kws-<kernels>/kws-<kernels>.out and .map
# Only keyword spotting: the other three models do not fit this chip (128 kB flash, 32 kB RAM).
# Needs the MSPM0 SDK, TI Arm Clang and SysConfig (found by tools/frl/toolpath.py; FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG override).
# Env: OUT (default ports/mlperf-tiny-ti/out-work/g5187), OPT (default -Os), JOBS (default 6), STACK (default 3072).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$P/../.." && pwd)"
KS="${1:?ref or cmsis}"; ARENA="${2:-23040}"; OPT="${OPT:--Os}"; JOBS="${JOBS:-6}"; STACK="${STACK:-3072}"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK="$(tp mspm0_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SC="$(tp sysconfig --version 1.28.0)" || exit 2
T="$REPO/third-party/tflite-micro"; N="$REPO/third-party/cmsis-nn"; K="$T/tensorflow/lite/micro/kernels"; M="$REPO/third-party/mlperf-tiny"
OUT="${OUT:-$P/out-work/g5187}"; G="$OUT/gen"; OBJ="$OUT/obj-$KS"; IMG="$OUT/kws-$KS"; mkdir -p "$G" "$OBJ" "$IMG"
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
if [ ! -f "$G/ti_msp_dl_config.c" ]; then
  cp "$HERE/mlperf-cpu.syscfg" "$G/"
  "$SC" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/mlperf-cpu.syscfg" > "$OUT/sysconfig.log" 2>&1 || { echo "SysConfig failed"; tail -5 "$OUT/sysconfig.log"; exit 1; }
fi
SDKINC="@$G/device.opt -I$G -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source"
CORE="arena_allocator/non_persistent_arena_buffer_allocator.cc arena_allocator/persistent_arena_buffer_allocator.cc arena_allocator/single_arena_buffer_allocator.cc flatbuffer_conversions.cc flatbuffer_utils.cc memory_helpers.cc memory_planner/greedy_memory_planner.cc memory_planner/linear_memory_planner.cc micro_allocation_info.cc micro_allocator.cc micro_common.cc micro_context.cc micro_interpreter.cc micro_interpreter_context.cc micro_interpreter_graph.cc micro_log.cc micro_op_resolver.cc micro_resource_variable.cc micro_time.cc micro_utils.cc system_setup.cc"
SRC=""; for f in $CORE; do SRC="$SRC $T/tensorflow/lite/micro/$f"; done
for f in internal/common.cc internal/portable_tensor_utils.cc internal/quantization_util.cc internal/tensor_ctypes.cc kernel_util.cc add_common.cc conv_common.cc depthwise_conv_common.cc fully_connected_common.cc pooling_common.cc reshape.cc reshape_common.cc softmax_common.cc; do SRC="$SRC $K/$f"; done
INC="-I$T -I$T/third_party/flatbuffers/include -I$T/third_party/kissfft"; APPINC="$INC -I$M -I$P/src"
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
LOG="$OUT/build-$KS.log"; : > "$LOG"; cmds="$OUT/cmds-$KS.txt"; : > "$cmds"
for s in $SRC; do o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] || echo "$CXX -c $s -o $o" >> "$cmds"; done
for s in $NNSRC; do o="$OBJ/$(echo "${s#$REPO/}" | tr '/' '_').o"; [ "$o" -nt "$s" ] || echo "$CCC -c $s -o $o" >> "$cmds"; done
if [ -s "$cmds" ]; then python3 -I - "$cmds" "$JOBS" >> "$LOG" 2>&1 <<'PY'
import sys, shlex, subprocess, concurrent.futures as cf
cmds = [l for l in open(sys.argv[1]).read().splitlines() if l.strip()]
def run(c):
    r = subprocess.run(shlex.split(c), capture_output=True, text=True); return r.stdout + r.stderr
with cf.ThreadPoolExecutor(int(sys.argv[2])) as ex:
    for out in ex.map(run, cmds): sys.stdout.write(out)
PY
fi
if grep -E "error" "$LOG" | head -5 | grep -q .; then echo "LIBRARY BUILD ERRORS"; grep -E "error" "$LOG" | head -10; exit 1; fi
python3 -I "$REPO/ports/mlperf-tiny-tflm/host/blob.py" "$M/kws/trained_models/kws_ref_model.tflite" "$IMG/model.cc"
D="-DMLP_MODEL=1 -DMLP_ARENA_BYTES=$ARENA -DMAX_DB_INPUT_SIZE=490 -DTH_MODEL_VERSION=EE_MODEL_VERSION_KWS01"
APPF="$ARCH $OPT -w -ffunction-sections -fdata-sections $D"
"$CC/bin/tiarmclang" $APPF -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics $APPINC $DEF -c "$P/src/th_tflm.cc" -o "$IMG/th.o" >> "$LOG" 2>&1 || { echo "th_tflm.cc failed"; tail -20 "$LOG"; exit 1; }
"$CC/bin/tiarmclang" $APPF -std=c++17 -c "$IMG/model.cc" -o "$IMG/model.o" >> "$LOG" 2>&1 || { echo "model failed"; exit 1; }
"$CC/bin/tiarmclang" $APPF -std=gnu11 -Dnullptr=NULL -I"$M" -x c -c "$M/api/internally_implemented.cpp" -o "$IMG/api.o" >> "$LOG" 2>&1 || { echo "api failed"; tail -10 "$LOG"; exit 1; }
"$CC/bin/tiarmclang" $APPF -std=gnu11 $SDKINC -I"$P/src" -c "$HERE/port.c" -o "$IMG/port.o" >> "$LOG" 2>&1 || { echo "port.c failed"; tail -20 "$LOG"; exit 1; }
"$CC/bin/tiarmclang" $APPF -std=gnu11 $SDKINC -c "$G/ti_msp_dl_config.c" -o "$IMG/cfg.o" >> "$LOG" 2>&1 || { echo "syscfg c failed"; tail -10 "$LOG"; exit 1; }
"$CC/bin/tiarmclang" $APPF -std=gnu11 $SDKINC -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g518x_ticlang.c" -o "$IMG/startup.o" >> "$LOG" 2>&1 || { echo "startup failed"; exit 1; }
sed -E "s/--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > "$IMG/device_linker.cmd"
( cd "$IMG" && "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 th.o model.o api.o port.o cfg.o startup.o "$OBJ"/*.o -l"$G/device.cmd.genlibs" -L"$SDK/source" ./device_linker.cmd \
  -Wl,--heap_size=256 -Wl,--rom_model -Wl,--reread_libs -Wl,--unused_section_elimination=on -Wl,-m,kws-$KS.map -L"$CC/lib" -llibc.a -llibc++.a -llibc++abi.a -o kws-$KS.out > link.log 2>&1 )
if [ ! -f "$IMG/kws-$KS.out" ] || grep -q -iE "error|does not fit|overflow" "$IMG/link.log"; then
  echo "LINK FAILED kws $KS arena=$ARENA"; grep -iE "error|does not fit|overflow|placement fails|undefined" "$IMG/link.log" | head -12; exit 1
fi
grep -E '^ +(BCR|BSL)_CONFIG ' "$IMG/kws-$KS.map" | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
F=$(grep -E '^ +FLASH ' "$IMG/kws-$KS.map" | awk '{print $4}'); R=$(grep -E '^ +SRAM ' "$IMG/kws-$KS.map" | awk '{print $4}')
echo "kws $KS opt=$OPT flash_used=$((16#$F)) of 131072 ram_used=$((16#$R)) of 32768 arena=$ARENA stack=$STACK" | tee "$IMG/size.txt"
