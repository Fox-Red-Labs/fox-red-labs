#!/bin/bash
# Build the Mac reference program of the sensor-fusion benchmark. No board, no probe.
#   host/build_host.sh <out folder> [extra compiler flags, for example -ffp-contract=on or -DFUSION_USE_NORMAL_SQRT]
# FB_FIRST_ROW picks the first table row (default 0; 6144 is the window with the most motion).
# Fusion is read from $FUSION_DIR, else third-party/fusion, else the copy fetch.sh leaves in out-work/fusion.
# SPDX-License-Identifier: BSD-3-Clause
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
OUT="${1:?out folder}"; shift || true
FUSION="${FUSION_DIR:-}"
[ -n "$FUSION" ] || { [ -d "$REPO/third-party/fusion/Fusion" ] && FUSION="$REPO/third-party/fusion"; } || FUSION="$HERE/out-work/fusion"
[ -f "$FUSION/Fusion/FusionAhrs.c" ] || { echo "Fusion not found: run ports/sensor-fusion-bench/fetch.sh"; exit 2; }
mkdir -p "$OUT"
[ -f "$OUT/fb_table.h" ] || python3 "$HERE/host/gen_table.py" "$FUSION/Examples/Python/sensor_data.csv" "$OUT/fb_table.h" 1024 "${FB_FIRST_ROW:-0}"
cc -std=c11 -O2 -ffp-contract=off -Wall -Wextra "$@" -I"$OUT" -I"$HERE/src" -I"$FUSION/Fusion" \
  "$HERE/boards/host/main_host.c" "$HERE/src/fb_core.c" "$FUSION/Fusion/FusionAhrs.c" -lm -o "$OUT/fb_host"
echo "built $OUT/fb_host"
