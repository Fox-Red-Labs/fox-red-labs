#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Hobby builds: clean build of one build for one board. Usage: driverlib/build.sh <build> <board>
#   build: button-knob-dim | led-sequences | parking-sensor | weather-station | servo-pantilt | pir-alarm
#   board: mspm0g3519 | mspm0g3507 | mspm0l1306
# Runs SysConfig on <build>/boards/<board>/<build>.syscfg, compiles the build's C files, common/hobby_text.c, glue_dl.c
# and TI's startup file with TI Arm Clang -Os, links with the generated linker file. Tools are found through
# tools/frl/toolenv.py (docs/install-routes.md, "Your computer"). Output: build/<build>-<board>/hobby.out (git-ignored);
# the map goes to maps/<build>-<board>.map and the log to logs/.
set -euo pipefail
BUILD="${1:?build name}"; B="${2:?board: mspm0g3519, mspm0g3507 or mspm0l1306}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SDK=""; CGT=""; SYSCFG=""   # found the way frl finds them: the validated versions first, on macOS, Linux and Windows;
while IFS= read -r -d '' a; do   # FRL_MSPM0_SDK, FRL_TICLANG and FRL_SYSCONFIG override (docs/install-routes.md, "Your computer")
  case "$a" in MSPM0_SDK_INSTALL_DIR=*) SDK=${a#*=};; TICLANG_ARMCOMPILER=*) CGT=${a#*=};; SYSCONFIG_TOOL=*) SYSCFG=${a#*=};; esac
done < <(python3 "$HERE/../../tools/frl/toolenv.py" mspm0)
[ -n "$SDK" ] && [ -n "$CGT" ] && [ -n "$SYSCFG" ] || exit 2   # toolenv has already named the missing tool and where to get it
case "$B" in
  mspm0g3507) STARTUP=startup_mspm0g350x_ticlang.c ;;
  mspm0l1306) STARTUP=startup_mspm0l130x_ticlang.c ;;
  mspm0g3519) STARTUP=startup_mspm0g351x_ticlang.c ;;
  *) echo "unknown board $B"; exit 2 ;;
esac
SRC="$HERE/$BUILD"; BC="$SRC/boards/$B"
[ -f "$BC/$BUILD.syscfg" ] || { echo "no $BC/$BUILD.syscfg (run gen_boards.py)"; exit 2; }
O="$HERE/build/$BUILD-$B"; LOG="$HERE/logs/$BUILD-$B.log"
rm -rf "$O"; mkdir -p "$O/gen" "$HERE/maps" "$HERE/logs"
EXTRA=()
U8="$HERE/../../third-party/u8g2"
if [ "$BUILD" = weather-station ]; then
  for f in "$U8"/csrc/*.c; do
    case "$(basename "$f")" in u8g2_d_setup.c|u8g2_d_memory.c) ;; *) EXTRA+=("$f") ;; esac
  done
  EXTRA+=("$U8/extract/fonts_extract.c")
fi
t0=$(python3 -c 'import time;print(time.time())')
(
  set -euo pipefail
  echo "== sysconfig"; "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$O/gen" "$BC/$BUILD.syscfg"
  [ -f "$O/gen/ti_msp_dl_config.c" ] || { echo "SysConfig produced no code"; exit 1; }
  CF=(-I"$O/gen" -I"$BC" -I"$HERE/common" -I"$U8/csrc" @"$O/gen/device.opt" -I"$SDK/source/third_party/CMSIS/Core/Include" -I"$SDK/source"
      -Os -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -Wall -gdwarf-3)
  for f in "$SRC"/*.c "$HERE/common/hobby_text.c" "$HERE/driverlib/glue_dl.c" "$O/gen/ti_msp_dl_config.c" \
           "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$STARTUP" ${EXTRA[@]+"${EXTRA[@]}"}; do
    echo "== cc $(basename "$f")"; "$CGT/bin/tiarmclang" "${CF[@]}" -c "$f" -o "$O/$(basename "${f%.c}").o"
  done
  echo "== link"
  "$CGT/bin/tiarmclang" -mcpu=cortex-m0plus -march=thumbv6m -mthumb -Wl,-u,_c_int00 "$O"/*.o \
    -Wl,-l"$O/gen/device.cmd.genlibs" -L"$SDK/source" "$O/gen/device_linker.cmd" \
    -Wl,-m,"$O/hobby.map" -Wl,--rom_model -Wl,--warn_sections -L"$CGT/lib" -llibc.a -o "$O/hobby.out"
) > "$LOG" 2>&1 || { tail -25 "$LOG"; exit 1; }
t1=$(python3 -c 'import time;print(time.time())')
sed "s#/Users/[^/]*#~#g" "$O/hobby.map" > "$HERE/maps/$BUILD-$B.map"   # no home path in a committed map
echo "== clean build $(python3 -c "print(round($t1-$t0,1))") s" >> "$LOG"
echo "$BUILD $B: $(python3 "$HERE/tools/sizes.py" "$HERE/maps/$BUILD-$B.map")"
