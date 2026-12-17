#!/bin/bash
# Host reference for the RNNoise image: builds hostb/rn_host.c with the same sources twice and compares each output with the board's
# last 40 frames (host/check_rn.py) and with the board's CRC-32 of all 80 frames.
#   default:  cc -O2 (on an Arm Mac this uses NEON and fused multiply-add, which the Cortex-R5F does not have)
#   scalar:   cc -O2 with NEON off and no fused multiply-add, the same arithmetic as the board build
# usage: host/check_rnnoise.sh logs/rnn-ram-r1.log [more board logs]. Needs fetch.sh done, cc, python3 with numpy.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; RN="$HERE/upstream/rnnoise"; OUT="$HERE/build/host"; mkdir -p "$OUT"
SRCS=""; for f in celt_lpc denoise kiss_fft nnet nnet_default parse_lpcnet_weights pitch rnn rnnoise_data_little rnnoise_tables; do SRCS="$SRCS $RN/src/$f.c"; done
INC="-DHAVE_CONFIG_H -I$HERE/src/rnncfg -I$RN/include -I$RN/src -I$HERE/src/rnncfg/shim"
cc -O2 -w $INC "$HERE/hostb/rn_host.c" $SRCS -lm -o "$OUT/rn_host_default"
cc -O2 -w -ffp-contract=off -DDISABLE_NEON -U__ARM_NEON -U__ARM_NEON__ $INC "$HERE/hostb/rn_host.c" $SRCS -lm -o "$OUT/rn_host_scalar"
for v in default scalar; do
  "$OUT/rn_host_$v" > "$OUT/rn_$v.s16" 2> "$OUT/rn_$v.err"
  echo "host build $v: $(cat "$OUT/rn_$v.err"), CRC-32 of all 80 frames $(python3 -I -c "import sys,zlib; print('%08x' % zlib.crc32(open(sys.argv[1],'rb').read()))" "$OUT/rn_$v.s16")"
  for log in "$@"; do echo "  $(basename "$log") against $v: $(python3 -I "$HERE/host/check_rn.py" "$log" "$OUT/rn_$v.s16")"; done
done
for log in "$@"; do echo "board $(basename "$log"): $(grep '^INFO rnnoise_little' "$log")"; done
