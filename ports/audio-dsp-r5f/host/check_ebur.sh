#!/bin/bash
# Host reference for the loudness meter: bench_ebur.c built for the Mac (HOST_BUILD) from the same libebur128 sources; prints the same EBUR line
# the board prints. Compare with `grep ^EBUR logs/ebur-r1.log`. Needs fetch.sh done.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; E="$HERE/upstream/libebur128/ebur128"; OUT="$HERE/build/host"; mkdir -p "$OUT"
cc -O2 -w -DHOST_BUILD -I"$HERE/src" -I"$E" -I"$E/queue" "$HERE/src/bench_ebur.c" "$E/ebur128.c" -lm -o "$OUT/ebur_host"
echo "host: $("$OUT/ebur_host")"
for log in "$@"; do echo "board $(basename "$log"): $(grep '^EBUR ' "$log")"; done
