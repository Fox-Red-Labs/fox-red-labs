#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build the sensor-fusion benchmark for the LAUNCHXL-F2800137 (C28x, FPU32) as a flash image. BUILD ONLY: never touches a probe or a board.
#   ports/sensor-fusion-bench/boards/f2800137/build.sh <O2|Os> [normal-sqrt]
#   FB_RAM=1 ...build.sh <O2|Os>   a RAM image with a 256-row table (the full one does not fit): nothing is written to flash.
#     The benchmark repeats the table, so compare it with a Mac reference built from the same 256 rows (README).
#   output: ports/sensor-fusion-bench/out-work/f2800137-<opt>[-sqrt]/ (fb.out, fb.map, build.log), logs/size-*.txt, logs/code-*.txt
# Floating point: --fp_mode=strict --fp_reassoc=off. Verified in `cl2000 --help` (ti-cgt-c2000 25.11.1.LTS): fp_mode strict is
# the default, fp_reassoc defaults to ON (so it is switched off here). The C28x FPU32 has MPYF32 and ADDF32 as separate
# instructions and no fused multiply-add, so there is no contraction option to turn off.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$P/../.." && pwd)"
OPT="${1:?O2 or Os}"; V="${2:-}"
case "$OPT" in O2) OF="--opt_level=2";; Os) OF="--opt_level=2 --opt_for_speed=0";; *) echo "opt? O2|Os"; exit 1;; esac
SQ=""; TAG="$OPT"
case "$V" in "") ;; normal-sqrt) SQ="--define=FUSION_USE_NORMAL_SQRT"; TAG="$OPT-sqrt";; *) echo "variant? normal-sqrt"; exit 1;; esac
RAM="${FB_RAM:-}"; ROWS=1024; FL="--define=_FLASH"; LNK="$HERE/flash_lnk.cmd"
[ -n "$RAM" ] && { TAG="$TAG-ram"; ROWS=256; FL=""; LNK="$HERE/ram_lnk.cmd"; }
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
C2K="$(tp c2000ware --path)" || exit 2
CGT="$(tp c2000_cgt --path)" || exit 2
FUSION="${FUSION_DIR:-}"
[ -n "$FUSION" ] || { [ -d "$REPO/third-party/fusion/Fusion" ] && FUSION="$REPO/third-party/fusion"; } || FUSION="$P/out-work/fusion"
[ -f "$FUSION/Fusion/FusionAhrs.c" ] || { echo "Fusion not found: run ports/sensor-fusion-bench/fetch.sh"; exit 2; }
OUT="$P/out-work/f2800137-$TAG"; rm -rf "$OUT"; mkdir -p "$OUT/obj" "$P/logs"
python3 "$P/host/gen_table.py" "$FUSION/Examples/Python/sensor_data.csv" "$OUT/fb_table.h" $ROWS 0 || exit 1
D="$C2K/device_support/f280013x/common"; DL="$C2K/driverlib/f280013x/driverlib"
CF="-v28 -ml -mt --float_support=fpu32 --tmu_support=tmu0 --abi=eabi $OF --fp_mode=strict --fp_reassoc=off --c11 --define=CPU1 $FL --define=_LAUNCHXL_F2800137 --define=F280013x=1 --define=USE_PLL_SRC_XTAL --diag_suppress=10063 --diag_wrap=off $SQ -I$CGT/include -I$OUT -I$P/src -I$FUSION/Fusion -I$HERE -I$C2K -I$D/include -I$DL"
LOG="$OUT/build.log"; : > "$LOG"; cd "$OUT/obj"
for src in "$HERE/port.c" "$P/src/fb_core.c" "$P/src/fb_main.c" "$FUSION/Fusion/FusionAhrs.c" "$D/source/device.c" "$D/source/f280013x_codestartbranch.asm"; do
  echo "== $src" >> "$LOG"; uptime >> "$LOG"
  "$CGT/bin/cl2000" $CF -c "$src" >> "$LOG" 2>&1 || { echo "compile failed: $src"; grep -E "error" "$LOG" | head; exit 1; }
done
"$CGT/bin/cl2000" $CF -z --entry_point=code_start --stack_size=0x300 --heap_size=0 -i"$CGT/lib" --reread_libs --rom_model \
  -m "$OUT/fb.map" -o "$OUT/fb.out" *.obj "$LNK" -l"$DL/ccs/Release/driverlib.lib" -llibc.a >> "$LOG" 2>&1 || { echo "link failed"; tail -20 "$LOG"; exit 1; }
CGT_BIN="$CGT/bin" python3 "$HERE/map_report.py" "$OUT/fb.map" "$TAG" "$P/logs" || exit 1
tail -1 "$P/logs/size-f2800137-$TAG.txt"; echo "built $OUT/fb.out"
