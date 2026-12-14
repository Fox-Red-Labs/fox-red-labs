#!/bin/bash
# Host test of the libc gap fillers (strnlen, strlcpy, strtok_r) at the end of stm32_hal_extra.c. Usage: test/libc_gap_host.sh [outdir]
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${1:-${TMPDIR:-/tmp}/libc_gap_host}"; mkdir -p "$OUT"
sed -n '/^\/\* ---- libc names TI.s C library lacks/,$p' "$HERE/../stm32_hal_extra.c" | sed 's/^#ifndef strnlen/#if 1/' > "$OUT/libc_gap_block.inc"
[ -s "$OUT/libc_gap_block.inc" ] || { echo "block not found in stm32_hal_extra.c"; exit 1; }
cc -O1 -Wall -I"$OUT" -o "$OUT/libc_gap_host" "$HERE/libc_gap_host.c" && "$OUT/libc_gap_host"
