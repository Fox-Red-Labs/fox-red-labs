#!/bin/bash
# Build the Mac reference: ports/liquid-dsp/host/build_ref.sh <output binary>
# Same sources, same C flags (no fused multiply-add, no SIMD) as the chip image; only the compiler and the C library differ.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$(cd "$HERE/.." && pwd)"; REPO="$(cd "$P/../.." && pwd)"; L="$REPO/third-party/liquid-dsp"
OUT="${1:?output binary}"; O="$(mktemp -d "${TMPDIR:-/tmp}/ldref.XXXXXX")"
CC="${CC:-cc}"; FLAGS="-O2 -ffp-contract=off -fno-fast-math -std=gnu11 -w -DLIQUID_SUPPRESS_ERROR_OUTPUT=1 -I$L/include -I$P/board"
for s in $(cat "$P/sources.txt"); do "$CC" $FLAGS -c "$L/$s" -o "$O/$(echo "$s" | tr '/' '_').o" || { echo "compile failed: $s"; exit 1; }; done
"$CC" $FLAGS "$P/board/ld_test.c" "$P/host/ld_ref.c" "$O"/*.o -lm -o "$OUT" || exit 1
rm -rf "$O"; echo "built $OUT"
