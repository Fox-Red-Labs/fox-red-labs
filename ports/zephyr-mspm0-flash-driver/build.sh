#!/bin/bash
# Build one sample of a pull-request tree for one board with plain cmake and ninja (no west workspace needed).
#   build.sh <tree: z91500|z127578> <board> <sample dir under the tree> <out dir> [extra cmake args...]
# Variables: WS (folder holding the trees and modules/), TC (folder holding arm-zephyr-eabi), VENV (python venv with west and pyelftools).
set -euo pipefail
WS="${WS:?set WS}"; TC="${TC:?set TC}"; VENV="${VENV:?set VENV}"
TREE="$1"; BOARD="$2"; SAMPLE="$3"; OUT="$4"; shift 4
. "$VENV/bin/activate"
M="$WS/modules"
export ZEPHYR_BASE="$WS/$TREE" ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE="$TC/arm-zephyr-eabi/bin/arm-zephyr-eabi-"
cmake -GNinja -S "$ZEPHYR_BASE/$SAMPLE" -B "$OUT" -DBOARD="$BOARD" \
  -DZEPHYR_MODULES="$M/hal_ti;$M/cmsis_6;$M/picolibc" "$@" >"$OUT.cmake.log" 2>&1 || { tail -30 "$OUT.cmake.log"; exit 1; }
ninja -C "$OUT" 2>&1 | tail -25
