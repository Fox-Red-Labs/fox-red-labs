#!/bin/bash
# Build the checks with the Mac's C compiler against the stock libcanard source and save the output.
#   bash host/build_host.sh [output file]      needs a C compiler (cc)
# The library is the unedited source in third-party/libcanard.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; LC="$HERE/../../third-party/libcanard"
OUT="$HERE/out/host"; mkdir -p "$OUT"
cc -std=c11 -O1 -Wall -Wextra -DCANARD_IFACE_COUNT=1 -DCANARD_CONFIG_HEADER='"canard_config.h"' \
   -I"$LC/libcanard" -I"$LC/lib/cavl2" -I"$HERE/board" -o "$OUT/host_test" \
   "$HERE/host/host_main.c" "$HERE/board/test_core.c" "$LC/libcanard/canard.c" 2>"$OUT/host-build.txt" || { cat "$OUT/host-build.txt"; exit 1; }
"$OUT/host_test" > "${1:-$OUT/host-output.txt}" || true
tail -1 "${1:-$OUT/host-output.txt}"
