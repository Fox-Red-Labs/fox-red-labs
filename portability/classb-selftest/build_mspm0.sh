#!/bin/bash
# Build the self-test image for an LP-MSPM0 board against the stm32hal_on_mspm0 layer.
#   BOARD=mspm0g3507|mspm0g5187 ./build_mspm0.sh                       output: out/stl_<board>/stl_<board>.out
# BOARD=mspm0l2228 needs L2228_SYSCFG (the layer's boards/mspm0l2228/selftest.syscfg) and LAYER_BUILD (a layer build.sh that knows the board).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; L="$REPO/portability/shim/stm32hal_on_mspm0"
BOARD="${BOARD:-mspm0g3507}"; XTRA=()
case "$BOARD" in
  mspm0g3507) SC="$L/test/selftest.syscfg";;
  mspm0g5187) SC="$L/boards/mspm0g5187/selftest.syscfg";;
  mspm0l2228) SC="${L2228_SYSCFG:?set L2228_SYSCFG}"; XTRA=(-DSTL_CRC_SLOT=0x3F000u);;
  *) echo "unknown BOARD $BOARD"; exit 1;;
esac
mkdir -p "$HERE/out"
OUT="$HERE/out" "${LAYER_BUILD:-$L/build.sh}" "stl_$BOARD" "$SC" "$HERE"/src/*.c "$HERE/port/stl_port_mspm0.c" "$HERE/board/main.c" -DUSE_HAL_DRIVER "-I$HERE/src" -Os ${XTRA[@]+"${XTRA[@]}"} ${STL_FLAGS:-} 2>&1 | tail -6
