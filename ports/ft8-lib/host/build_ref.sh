#!/bin/bash
# Build the Mac reference decoder. Usage: ports/ft8-lib/host/build_ref.sh <out binary> [-DFT8R_RATE=.. -DFT8R_FMIN=.. -DFT8R_FMAX=.. -DFT8R_TOSR=.. -DFT8R_FOSR=..]
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; L="$REPO/third-party/ft8_lib"
OUT="$1"; shift
cc -O2 -w -DHAVE_STPCPY "-DLOG_PRINTF(...)=((void)0)" "$@" -I"$L" -I"$HERE/../board" \
  "$L"/ft8/{constants,crc,decode,encode,ldpc,message,text}.c "$L"/common/monitor.c "$L"/fft/kiss_fft.c "$L"/fft/kiss_fftr.c \
  "$HERE/../board/ft8_run.c" "$HERE/ft8_ref.c" -lm -o "$OUT"
