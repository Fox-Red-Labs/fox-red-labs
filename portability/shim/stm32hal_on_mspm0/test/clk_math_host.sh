#!/bin/bash
# Host test of the clock conversions. Usage: test/clk_math_host.sh [outdir]
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${1:-${TMPDIR:-/tmp}/clk_math_host}"; mkdir -p "$OUT"
cc -O1 -Wall -o "$OUT/clk_math_host" "$HERE/clk_math_host.c" && "$OUT/clk_math_host"
cc -O1 -Wall -D__MSPM0G5187__ -o "$OUT/clk_math_host_g5187" "$HERE/clk_math_host.c" && "$OUT/clk_math_host_g5187" | tail -3
cc -O1 -Wall -D__MSPM0G3519__ -o "$OUT/clk_math_host_g3519" "$HERE/clk_math_host.c" && "$OUT/clk_math_host_g3519" | tail -1
