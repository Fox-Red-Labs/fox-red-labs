#!/bin/bash
# Build and run the same checks on the Mac with the stock nanopb source (no patch) and save the output.
#   bash host/build_host.sh [log file]      needs a C compiler (cc) and the generated files in gen/
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; NP="$HERE/../../third-party/nanopb"
OUT="$HERE/out/host"; mkdir -p "$OUT"
cc -std=c11 -O1 -Wall -Wextra -I"$NP" -I"$HERE/gen" -I"$HERE/board" -o "$OUT/host_test" \
   "$HERE/host/host_main.c" "$HERE/board/test_core.c" "$HERE/gen/stress.pb.c" "$NP/pb_common.c" "$NP/pb_encode.c" "$NP/pb_decode.c" 2>"$OUT/host-build.txt" || { cat "$OUT/host-build.txt"; exit 1; }
"$OUT/host_test" > "${1:-$OUT/host-output.txt}"
tail -1 "${1:-$OUT/host-output.txt}"
