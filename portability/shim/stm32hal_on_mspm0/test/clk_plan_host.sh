#!/bin/bash
# Run the clock planner on the host for each device (arithmetic only). Usage: test/clk_plan_host.sh [outdir]
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
OUT="${1:-${TMPDIR:-/tmp}/clk_plan_host}"; mkdir -p "$OUT"
for dev in MSPM0G3507 MSPM0G3519 MSPM0G5187 MSPM0L1306 MSPM0L2228 MSPM0C1104; do
  echo "== $dev"; cc -D__${dev}__ -I"$SDK/source" "$HERE/clk_plan_host.c" -o "$OUT/plan_$dev" && "$OUT/plan_$dev"
done
