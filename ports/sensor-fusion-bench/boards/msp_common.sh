# Shared build steps for the MSPM0 and MSPM33 boards of the sensor-fusion benchmark. Sourced by boards/<board>/build.sh,
# which sets BOARD, SDKKIND, ARCH, STARTUP and SYSCFG_FILE. BUILD ONLY: never touches a probe or a board.
# SPDX-License-Identifier: BSD-3-Clause
set -euo pipefail
P="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$P/../.." && pwd)"
O="${1:-Os}"; VAR="${2:-}"
case "$O" in Os|O2|O3) ;; *) echo "usage: build.sh <Os|O2|O3> [normal-sqrt]   (FB_FIRST_ROW=6144 picks the moving rows)"; exit 1;; esac
TAG="$BOARD-$O"; DEFS=""
case "$VAR" in "") ;; normal-sqrt) TAG="$TAG-sqrt"; DEFS="-DFUSION_USE_NORMAL_SQRT";; *) echo "variant? normal-sqrt"; exit 1;; esac
FIRST="${FB_FIRST_ROW:-0}"; [ "$FIRST" = 0 ] || TAG="$TAG-row$FIRST"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK="$(tp "$SDKKIND" --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG="$(tp sysconfig --version 1.28.0)" || exit 2
FUSION="${FUSION_DIR:-}"
[ -n "$FUSION" ] || { [ -d "$REPO/third-party/fusion/Fusion" ] && FUSION="$REPO/third-party/fusion"; } || FUSION="$P/out-work/fusion"
[ -f "$FUSION/Fusion/FusionAhrs.c" ] || { echo "Fusion not found: run ports/sensor-fusion-bench/fetch.sh"; exit 2; }
LOAD=$(sysctl -n vm.loadavg | awk '{print int($2)}'); [ "$LOAD" -gt 30 ] && [ -z "${FB_IGNORE_LOAD:-}" ] && { echo "Mac busy (load $LOAD): not compiling"; exit 3; }
OUT="$P/out-work/$TAG"; G="$OUT/gen"; rm -rf "$OUT"; mkdir -p "$G"
CLANG="$CC/bin/tiarmclang"
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/$SYSCFG_FILE" > "$OUT/sysconfig.log" 2>&1 \
  || { echo "SYSCONFIG FAILED"; tail -8 "$OUT/sysconfig.log"; exit 1; }
python3 "$P/host/gen_table.py" "$FUSION/Examples/Python/sensor_data.csv" "$OUT/fb_table.h" 1024 "$FIRST" > /dev/null
CF="$ARCH -$O -std=gnu11 -ffp-contract=off -ffunction-sections -fdata-sections -gdwarf-3"
SI="-I$G -I$SDK/source -I$SDK/source/third_party/CMSIS/Core/Include"
b() { echo "$*" >> "$OUT/build.log"; "$@" >> "$OUT/build.log" 2>&1 || { echo "COMPILE FAILED"; tail -15 "$OUT/build.log"; exit 1; }; }
b "$CLANG" $CF $DEFS -Wall -I"$FUSION/Fusion" -c "$FUSION/Fusion/FusionAhrs.c" -o "$OUT/FusionAhrs.o"
b "$CLANG" $CF $DEFS -Wall -I"$FUSION/Fusion" -I"$OUT" -I"$P/src" -c "$P/src/fb_core.c" -o "$OUT/fb_core.o"
b "$CLANG" $CF -Wall -I"$P/src" -c "$P/src/fb_main.c" -o "$OUT/fb_main.o"
b "$CLANG" $CF -Wall "@$G/device.opt" $SI -I"$P/src" -c "$HERE/port.c" -o "$OUT/port.o"
b "$CLANG" $CF -w "@$G/device.opt" $SI -c "$G/ti_msp_dl_config.c" -o "$OUT/ti_msp_dl_config.o"
b "$CLANG" $CF -w "@$G/device.opt" $SI -c "$SDK/source/$STARTUP" -o "$OUT/startup.o"
sed -E "s/^--stack_size=[0-9]+/--stack_size=${STACK:-2048}/" "$G/device_linker.cmd" > "$OUT/linker.cmd"
"$CLANG" $ARCH -Wl,-u,_c_int00 "$OUT"/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$OUT/linker.cmd" \
  -Wl,-m,"$OUT/fb.map" -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o "$OUT/fb.out" > "$OUT/link.log" 2>&1 \
  || { echo "LINK FAILED"; grep -iE "error|undefined|not fit" "$OUT/link.log" | head -12; exit 1; }
MAP="$OUT/fb.map"
MEMTAB="$(awk '/^MEMORY CONFIGURATION/{f=1;next} /^SEGMENT ALLOCATION MAP/{f=0} f && $2 ~ /^[0-9a-f]{8}$/' "$MAP")"
# nothing may sit outside main flash and RAM (boot configuration areas stay empty)
echo "$MEMTAB" | awk '$1!="FLASH" && $1!="SRAM" && $4!="00000000"{print "NONMAIN OR OTHER REGION USED: " $0; bad=1} END{exit bad}' || exit 1
FU=$((16#$(echo "$MEMTAB" | awk '$1=="FLASH"{print $4}'))); RU=$((16#$(echo "$MEMTAB" | awk '$1=="SRAM"{print $4}')))
FT=$("$CC/bin/tiarmsize" "$OUT/FusionAhrs.o" | awk 'NR==2{print $1}'); CT=$("$CC/bin/tiarmsize" "$OUT/fb_core.o" | awk 'NR==2{print $1}')
echo "$BOARD opt=-$O ${VAR:-fast-inverse-sqrt} first_row=$FIRST flash_used=$FU ram_used=$RU (stack ${STACK:-2048}) FusionAhrs.o_text=$FT fb_core.o_text=$CT (holds the 36864 B table)" | tee "$OUT/size.txt"
