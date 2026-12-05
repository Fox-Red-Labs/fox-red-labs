#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Holiday lights for the LP-MSPM0G3507: ./build.sh [--flash] [--probe <serial>] [--count N] [--order grb|rgb|...] [--mode <name>]
# Same tool locations and flags as portability/hobby/driverlib/build.sh (MSPM0 SDK 2.11.00.07, TI Arm Clang -Os,
# SysConfig 1.26.3 or 1.28.0). Output: out/mspm0g3507/holiday-lights/holiday.out (git-ignored, docs/repo-layout.md); map in maps/.
# With --flash it runs tools/preflight_image.py, backs the board up, writes the image and checks it, all through
# tools/frl/frl.py. Never run --flash on a board another program is using (check `xdsdfu -e` and data/board-ids.json).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
TOP="$(cd "$HERE/../../../.." && pwd)"
FLASH=""; PROBE=""; COUNT=8; ORDER=grb; MODE=warm
while [ $# -gt 0 ]; do
  case "$1" in
    --flash) FLASH=1; shift ;;
    --probe) PROBE="${2:?--probe needs a serial}"; shift 2 ;;
    --count) COUNT="${2:?--count needs a number}"; shift 2 ;;
    --order) ORDER="${2:?--order needs grb, rgb, brg, rbg, gbr or bgr}"; shift 2 ;;
    --mode) MODE="${2:?--mode needs a mode name}"; shift 2 ;;
    *) echo "usage: ./build.sh [--flash] [--probe <serial>] [--count N] [--order grb|rgb|brg|rbg|gbr|bgr]" >&2; exit 2 ;;
  esac
done
case "$ORDER" in grb|rgb|brg|rbg|gbr|bgr) ;; *) echo "--order: grb, rgb, brg, rbg, gbr or bgr" >&2; exit 2 ;; esac
case "$MODE" in warm|candy|twinkle|snow|chase|rainbow|breathe|candle|countdown|party|colors) ;; *) echo "--mode: warm, candy, twinkle, snow, chase, rainbow, breathe, candle, countdown, party or colors" >&2; exit 2 ;; esac
SDK=/Applications/ti/mspm0_sdk_2_11_00_07
CGT=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS
SYSCFG=/Applications/ti/sysconfig_1.26.3/sysconfig_cli.sh
[ -x "$SYSCFG" ] || SYSCFG=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh
O="$TOP/out/mspm0g3507/holiday-lights"; LOG="$O.log"
rm -rf "$O"; mkdir -p "$O/gen" "$HERE/maps"
(
  set -euo pipefail
  echo "== sysconfig"; "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$O/gen" "$HERE/holiday.syscfg"
  [ -f "$O/gen/ti_msp_dl_config.c" ] || { echo "SysConfig produced no code"; exit 1; }
  CF=(-I"$O/gen" -I"$TOP/portability/holiday-lights" @"$O/gen/device.opt" -I"$SDK/source/third_party/CMSIS/Core/Include" -I"$SDK/source"
      -DHL_NO_EXT -DHL_MAX_PIXELS=200u -DHL_BOARD_COUNT="${COUNT}u" -DHL_BOARD_ORDER="\"$ORDER\"" -DHL_BOARD_MODE="\"$MODE\""
      -Os -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3)
  for f in "$HERE/main.c" "$TOP/portability/holiday-lights/hl.c" "$TOP/portability/holiday-lights/hl_ws2812.c" "$O/gen/ti_msp_dl_config.c" \
           "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c"; do
    echo "== cc $(basename "$f")"; "$CGT/bin/tiarmclang" "${CF[@]}" -c "$f" -o "$O/$(basename "${f%.c}").o"
  done
  echo "== link"
  "$CGT/bin/tiarmclang" -mcpu=cortex-m0plus -march=thumbv6m -mthumb -Wl,-u,_c_int00 "$O"/*.o \
    -Wl,-l"$O/gen/device.cmd.genlibs" -L"$SDK/source" "$O/gen/device_linker.cmd" \
    -Wl,-m,"$O/holiday.map" -Wl,--rom_model -Wl,--warn_sections -L"$CGT/lib" -llibc.a -o "$O/holiday.out"
) > "$LOG" 2>&1 || { tail -25 "$LOG"; exit 1; }
sed "s#/Users/[^/]*#~#g" "$O/holiday.map" > "$HERE/maps/holiday-mspm0g3507.map"   # no home path in a committed map
echo "holiday mspm0g3507: $(python3 "$TOP/portability/hobby/tools/sizes.py" "$HERE/maps/holiday-mspm0g3507.map")"
[ -n "$FLASH" ] || exit 0
cd "$TOP"
P=""; [ -z "$PROBE" ] || P="--probe $PROBE"
python3 tools/preflight_image.py mspm0g3507 "$O/holiday.out"
python3 tools/frl/frl.py backup --board mspm0g3507 $P
python3 tools/frl/frl.py flash --board mspm0g3507 --image "$O/holiday.out" $P
python3 tools/frl/frl.py verify-image --board mspm0g3507 --image "$O/holiday.out" $P
