#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build the benchmark layer for this machine: one program per model that speaks the runner's serial protocol on
# stdin and stdout (the "virtual DUT"). Same th_tflm.cc, same TFLM sources and reference kernels as the board images.
#   ports/mlperf-tiny-ti/host/build_vdut.sh <out folder>        -> <out>/vdut-kws, vdut-ad, vdut-ic, vdut-vww
# Needs a host C++17 compiler (c++) and python3. Touches no board.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$HERE/.."; REPO="$(cd "$P/../.." && pwd)"
OUT="${1:?out folder}"; mkdir -p "$OUT/obj"
T="$REPO/third-party/tflite-micro"; K="$T/tensorflow/lite/micro"; M="$REPO/third-party/mlperf-tiny"
TR="$M/benchmark/training"
SRC=""
for f in arena_allocator/non_persistent_arena_buffer_allocator.cc arena_allocator/persistent_arena_buffer_allocator.cc arena_allocator/single_arena_buffer_allocator.cc flatbuffer_conversions.cc flatbuffer_utils.cc memory_helpers.cc memory_planner/greedy_memory_planner.cc memory_planner/linear_memory_planner.cc micro_allocation_info.cc micro_allocator.cc micro_common.cc micro_context.cc micro_interpreter.cc micro_interpreter_context.cc micro_interpreter_graph.cc micro_log.cc micro_op_resolver.cc micro_resource_variable.cc micro_time.cc micro_utils.cc system_setup.cc; do SRC="$SRC $K/$f"; done
for f in internal/common.cc internal/portable_tensor_utils.cc internal/quantization_util.cc internal/tensor_ctypes.cc kernel_util.cc add_common.cc conv_common.cc depthwise_conv_common.cc fully_connected_common.cc pooling_common.cc reshape.cc reshape_common.cc softmax_common.cc add.cc conv.cc depthwise_conv.cc fully_connected.cc pooling.cc softmax.cc; do SRC="$SRC $K/kernels/$f"; done
INC="-I$T -I$T/third_party/flatbuffers/include -I$T/third_party/kissfft -I$M -I$P/src"
DEF="-DTF_LITE_STATIC_MEMORY -DTF_LITE_STRIP_ERROR_STRINGS"
# the TFLM library once
if [ ! -f "$OUT/obj/libtflm.a" ]; then
  i=0; for s in $SRC; do i=$((i+1)); c++ -O1 -std=c++17 -w $DEF $INC -c "$s" -o "$OUT/obj/t$i.o" & [ $((i % 6)) = 0 ] && wait; done; wait
  ar rcs "$OUT/obj/libtflm.a" "$OUT"/obj/t*.o
fi
build() {  # name id model.tflite input-bytes model-version arena
  python3 -I "$REPO/ports/mlperf-tiny-tflm/host/blob.py" "$3" "$OUT/obj/model-$1.cc"
  D="-DMLP_MODEL=$2 -DMLP_ARENA_BYTES=$6 -DMAX_DB_INPUT_SIZE=$4 -DTH_MODEL_VERSION=$5"
  cc -O1 -std=gnu11 -w $D -Dnullptr=NULL -I"$M" -x c -c "$M/api/internally_implemented.cpp" -o "$OUT/obj/api-$1.o"
  cc -O1 -std=gnu11 -w -I"$P/src" -c "$P/boards/host/port_posix.c" -o "$OUT/obj/port.o"
  c++ -O1 -std=c++17 -w $DEF $D $INC "$P/src/th_tflm.cc" "$OUT/obj/model-$1.cc" "$OUT/obj/api-$1.o" "$OUT/obj/port.o" "$OUT/obj/libtflm.a" -o "$OUT/vdut-$1"
  echo "built $OUT/vdut-$1"
}
# arenas: generous on the host (8-byte pointers need more than the chip does)
build kws 1 "$M/kws/trained_models/kws_ref_model.tflite" 490 EE_MODEL_VERSION_KWS01 65536
build ad  2 "$TR/anomaly_detection/trained_models/ad01_int8.tflite" 2560 EE_MODEL_VERSION_AD01 32768
build ic  3 "$TR/image_classification/trained_models/pretrainedResnet_quant.tflite" 3072 EE_MODEL_VERSION_IC01 131072
build vww 4 "$TR/visual_wake_words/trained_models/vww_96_int8.tflite" 27648 EE_MODEL_VERSION_VWW01 262144
