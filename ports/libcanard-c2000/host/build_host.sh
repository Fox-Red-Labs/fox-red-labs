#!/bin/bash
# Build and run the checks on the Mac and save the output.
#   bash host/build_host.sh [log file]      needs a C compiler (cc)
# The library is the stock source in third-party/libcanard. PATCHED=1 builds a copy with patches/c28x.patch applied instead (proves the patch changes nothing on the Mac).
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; LC="$HERE/../../third-party/libcanard"
OUT="$HERE/out/host"; mkdir -p "$OUT"
SRC="$LC/libcanard/canard.c"; INC="$LC/libcanard"
if [ "${PATCHED:-0}" = 1 ]; then
  rm -rf "$OUT/lib"; mkdir -p "$OUT/lib"; cp "$LC"/libcanard/canard.[ch] "$LC"/lib/cavl2/cavl2.h "$OUT/lib/"
  ( cd "$OUT/lib" && patch -s -p1 < "$HERE/patches/c28x.patch" ); SRC="$OUT/lib/canard.c"; INC="$OUT/lib"
fi
cc -std=c11 -O1 -Wall -Wextra -DCANARD_IFACE_COUNT=1 -DCANARD_CONFIG_HEADER='"canard_config.h"' \
   -I"$INC" -I"$LC/lib/cavl2" -I"$HERE/board" -o "$OUT/host_test" \
   "$HERE/host/host_main.c" "$HERE/board/test_core.c" "$SRC" 2>"$OUT/host-build.txt" || { cat "$OUT/host-build.txt"; exit 1; }
"$OUT/host_test" > "${1:-$OUT/host-output.txt}" || true
tail -1 "${1:-$OUT/host-output.txt}"
