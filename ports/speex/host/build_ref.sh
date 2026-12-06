#!/bin/bash
# Build the Mac reference: ports/speex/host/build_ref.sh <out binary> [fixed|float]   (default fixed; fixed is the one compared bit for bit)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; L="$REPO/third-party/speex"
MODE="${2:-fixed}"
if [ "$MODE" = fixed ]; then D="-DFIXED_POINT -DDISABLE_FLOAT_API -DUSE_KISS_FFT"; FFT="kiss_fft.c kiss_fftr.c"
else D="-DFLOATING_POINT -DUSE_SMALLFT"; FFT="smallft.c"; fi
SRC="bits.c cb_search.c exc_10_16_table.c exc_10_32_table.c exc_20_32_table.c exc_5_256_table.c exc_5_64_table.c exc_8_128_table.c fftwrap.c filters.c gain_table.c gain_table_lbr.c hexc_10_32_table.c hexc_table.c high_lsp_tables.c lpc.c lsp.c lsp_tables_nb.c ltp.c modes.c modes_wb.c nb_celp.c quant_lsp.c sb_celp.c speex.c speex_callbacks.c speex_header.c stereo.c vbr.c vq.c window.c $FFT"
FILES=""; for f in $SRC; do FILES="$FILES $L/libspeex/$f"; done
clang -O2 -w -std=gnu11 $D -DEXPORT= -DVAR_ARRAYS -include "$HERE/../board/spx_alloc.h" \
  -I"$HERE/../config" -I"$HERE/../config/speex" -I"$L/include" -I"$L/libspeex" -I"$HERE/../board" $FILES "$HERE/../board/speex_run.c" "$HERE/speex_ref.c" -lm -o "$1"
