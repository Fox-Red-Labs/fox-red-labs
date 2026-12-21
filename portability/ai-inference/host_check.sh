#!/bin/bash
# Host check: run the four room-occupancy models' plain-C code on this computer over their 20 test windows each, and check the class and
# all four logits against the values stored beside the windows (from the ONNX files). No board, no probe, no TI tool.
#   portability/ai-inference/host_check.sh
# Needs: clang (Xcode command line tools) or cc. -ffp-contract=off keeps the float input step the way the board compilers build it.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
O="${OCC_OUT:-$PWD/out/occ}/host"; mkdir -p "$O"
CCBIN="$(command -v clang || command -v cc)"
M="$HERE/models"
"$CCBIN" -O1 -ffp-contract=off -Wall -I"$M" -I"$M/occ_cnn_500" -I"$M/occ_cnn_2k" -I"$M/occ_cnn_8k" -I"$M/occ_cnn_30k" \
  "$HERE/host_main.c" "$M/occ_cnn_500/occ_cnn_500.c" "$M/occ_cnn_2k/occ_cnn_2k.c" "$M/occ_cnn_8k/occ_cnn_8k.c" "$M/occ_cnn_30k/occ_cnn_30k.c" -o "$O/occ_host"
"$O/occ_host" | tee "$O/occ_host.txt"
