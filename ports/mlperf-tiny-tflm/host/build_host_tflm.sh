#!/bin/bash
# Builds host_tflm: the same TFLite Micro sources and reference kernels as the board image, compiled for the Mac. Usage: build_host_tflm.sh <out binary>
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; T="$HERE/../../../third-party/tflite-micro"; K="$T/tensorflow/lite/micro"
SRC=""
for f in arena_allocator/non_persistent_arena_buffer_allocator.cc arena_allocator/persistent_arena_buffer_allocator.cc arena_allocator/single_arena_buffer_allocator.cc flatbuffer_conversions.cc flatbuffer_utils.cc memory_helpers.cc memory_planner/greedy_memory_planner.cc memory_planner/linear_memory_planner.cc micro_allocation_info.cc micro_allocator.cc micro_common.cc micro_context.cc micro_interpreter.cc micro_interpreter_context.cc micro_interpreter_graph.cc micro_log.cc micro_op_resolver.cc micro_resource_variable.cc micro_time.cc micro_utils.cc system_setup.cc; do SRC="$SRC $K/$f"; done
for f in internal/common.cc internal/portable_tensor_utils.cc internal/quantization_util.cc internal/tensor_ctypes.cc kernel_util.cc add_common.cc conv_common.cc depthwise_conv_common.cc fully_connected_common.cc pooling_common.cc reshape.cc reshape_common.cc softmax_common.cc add.cc conv.cc depthwise_conv.cc fully_connected.cc pooling.cc softmax.cc; do SRC="$SRC $K/kernels/$f"; done
c++ -O1 -std=c++17 -w -DTF_LITE_STATIC_MEMORY -DTF_LITE_STRIP_ERROR_STRINGS -I"$T" -I"$T/third_party/flatbuffers/include" -I"$T/third_party/kissfft" "$HERE/host_tflm.cc" $SRC -o "$1"
