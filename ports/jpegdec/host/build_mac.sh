#!/bin/bash
# Builds the Mac reference decoders into $OUT (default ./out-jpegdec-mac): jd_host_native (upstream as it is on Apple silicon: NEON, 64-bit bit buffer, unaligned reads)
# and jd_host_board (the code path the Cortex-M0+ takes: scalar, 32-bit bit buffer, aligned reads only). The second needs a scratch copy of the header with the
# two Apple-silicon switches turned off (sed below); PIXBUF, FILEBUF and FILEHW set the library's size macros in that copy, as build.sh does for the board; the upstream files in third-party/ are not touched.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; T="$REPO/third-party/jpegdec/src"
OUT="${OUT:-$PWD/out-jpegdec-mac}"; mkdir -p "$OUT/board-src"
python3 "$HERE/host/gen_images_h.py" "$OUT/jd_images.h"
cp "$T"/* "$OUT/board-src/"
sed -i '' -e 's/^#if defined (__aarch64__) || defined (__arm64__)$/#if 0/' -e 's/^#if defined(__arm64__) || defined(__aarch64__) || defined (__x86_64__)$/#if 0/' "$OUT/board-src/JPEGDEC.h"
[ -n "${PIXBUF:-}" ]  && sed -i '' "s/^#define MAX_BUFFERED_PIXELS .*/#define MAX_BUFFERED_PIXELS $PIXBUF/" "$OUT/board-src/JPEGDEC.h"
[ -n "${FILEBUF:-}" ] && sed -i '' "s/^#define JPEG_FILE_BUF_SIZE .*/#define JPEG_FILE_BUF_SIZE $FILEBUF/" "$OUT/board-src/JPEGDEC.h"
[ -n "${FILEHW:-}" ]  && sed -i '' "s/^#define FILE_HIGHWATER .*/#define FILE_HIGHWATER $FILEHW/" "$OUT/board-src/JPEGDEC.h"
sed -i '' -e 's/^#if !defined(HAS_SIMD) \&\& !defined(NO_SIMD) \&\& (defined(__arm64__) || defined(__aarch64__))$/#if 0/' "$OUT/board-src/jpeg.inl"
c++ -O2 -w -DJD_HOST -I"$T" -I"$HERE/board" -I"$OUT" "$HERE/board/jd_core.cpp" "$HERE/host/jd_host.cpp" "$T/JPEGDEC.cpp" -o "$OUT/jd_host_native"
c++ -O2 -w -DJD_HOST -DNO_SIMD -I"$OUT/board-src" -I"$HERE/board" -I"$OUT" "$HERE/board/jd_core.cpp" "$HERE/host/jd_host.cpp" "$OUT/board-src/JPEGDEC.cpp" -o "$OUT/jd_host_board"
echo "built $OUT/jd_host_native and $OUT/jd_host_board"
