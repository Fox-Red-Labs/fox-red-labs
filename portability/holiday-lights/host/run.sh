#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Host build of the holiday light engine: unit tests, then (with --gifs <dir>) one animated GIF per mode.
#   portability/holiday-lights/host/run.sh [--report] [--gifs <outdir>]
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/holiday-lights-host.$$"; mkdir -p "$OUT"; trap 'rm -rf "$OUT"' EXIT
CF=(-std=c99 -Wall -Wextra -pedantic -O2 -I"$HERE/..")
cc "${CF[@]}" "$HERE/test_hl.c" "$HERE/../hl.c" "$HERE/../hl_ws2812.c" "$HERE/../../boosterpacks/audio/halloween/ba_ws2812.c" -o "$OUT/test_hl"
REPORT=""; GIFS=""
while [ $# -gt 0 ]; do case "$1" in --report) REPORT=--report; shift ;; --gifs) GIFS="${2:?outdir}"; shift 2 ;; *) echo "usage: run.sh [--report] [--gifs outdir]" >&2; exit 2 ;; esac; done
cc "${CF[@]}" "$HERE/test_wled.c" "$HERE/../hl.c" "$HERE/../hl_wled.c" -o "$OUT/test_wled"
"$OUT/test_hl" $REPORT
"$OUT/test_wled"
if [ -n "$GIFS" ]; then
  cc "${CF[@]}" "$HERE/preview.c" "$HERE/../hl.c" -o "$OUT/preview"
  python3 "$HERE/gif.py" "$OUT/preview" "$GIFS"
fi
