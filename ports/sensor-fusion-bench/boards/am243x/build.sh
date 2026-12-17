#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build the sensor-fusion benchmark for the LP-AM243 (Cortex-R5F core 0) as a RAM image. BUILD ONLY: never touches a probe or a board.
#   ports/sensor-fusion-bench/boards/am243x/build.sh <O2|Os> [normal-sqrt]
#   output: ports/sensor-fusion-bench/out-work/am243x-<opt>[-sqrt]/ (fb.out, fb.map, build.log), logs/size-*.txt, logs/code-*.txt
# Env: SDK (MCU+ SDK for AM243x 12.01.00.33), CG (TI Arm Clang folder), SYSCFG (SysConfig folder), ISA (default -mthumb, as ports/audio-dsp-r5f).
# Floating point: -ffp-contract=off (no fused multiply-add), no -ffast-math. Same template and flags as ports/audio-dsp-r5f/build.sh.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$(cd "$HERE/../.." && pwd)"; REPO="$(cd "$P/../.." && pwd)"
OPT="${1:?O2 or Os}"; V="${2:-}"
case "$OPT" in O2) OF="-O2";; Os) OF="-Os";; *) echo "opt? O2|Os"; exit 1;; esac
SQ=""; TAG="$OPT"
case "$V" in "") ;; normal-sqrt) SQ="-DFUSION_USE_NORMAL_SQRT"; TAG="$OPT-sqrt";; *) echo "variant? normal-sqrt"; exit 1;; esac
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
SDK="${SDK:-$(ls -d "$HOME"/ti/mcu_plus_sdk_am243x_12_01_00_33 /Applications/ti/mcu_plus_sdk_am243x_12_01_00_33 2>/dev/null | head -1)}"
[ -f "$SDK/.metadata/product.json" ] || { echo "MCU+ SDK for AM243x 12.01.00.33 not found: set SDK"; exit 2; }
# the SDK's libraries were built with TI Arm Clang 4.0.x: use that when installed, else whatever toolpath finds
CG="${CG:-$(ls -d /Applications/ti/ti-cgt-armllvm_release "$HOME"/ti/ti-cgt-armllvm_release 2>/dev/null | head -1)}"
[ -x "$CG/bin/tiarmclang" ] || CG="$(tp ticlang --path)" || exit 2
SYSCFG="${SYSCFG:-$(dirname "$(tp sysconfig --version 1.27.0)")}"
FUSION="${FUSION_DIR:-}"
[ -n "$FUSION" ] || { [ -d "$REPO/third-party/fusion/Fusion" ] && FUSION="$REPO/third-party/fusion"; } || FUSION="$P/out-work/fusion"
[ -f "$FUSION/Fusion/FusionAhrs.c" ] || { echo "Fusion not found: run ports/sensor-fusion-bench/fetch.sh"; exit 2; }
OUT="$P/out-work/am243x-$TAG"; G="$P/out-work/am243x-gen"; rm -rf "$OUT"; mkdir -p "$OUT/o" "$P/logs"
if [ ! -f "$G/linker.cmd" ]; then   # TI's own CoreMark example configuration: 800 MHz, UART0 console
  mkdir -p "$G"
  "$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" \
    "$SDK/examples/benchmarks/coremark_benchmark/am243x-lp/r5fss0-0_nortos/example.syscfg" > "$G/sysconfig.log" 2>&1 || { echo SYSCONFIG FAILED; tail "$G/sysconfig.log"; exit 1; }
fi
python3 "$P/host/gen_table.py" "$FUSION/Examples/Python/sensor_data.csv" "$OUT/fb_table.h" 1024 0 || exit 1
CF="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 ${ISA:--mthumb} -g $OF -ffp-contract=off -ffunction-sections -fdata-sections -std=c11 -w"
DEF="-DSOC_AM243X -DOS_NORTOS $SQ"
INC="-I$OUT -I$P/src -I$FUSION/Fusion -I$CG/include/c -I$SDK/source -I$SDK/source/kernel/dpl/ -I$G"
cd "$OUT"; LOG="$OUT/build.log"; : > "$LOG"; OBJS=""
for pair in "port:$HERE/port.c" "fb_core:$P/src/fb_core.c" "fb_main:$P/src/fb_main.c" "FusionAhrs:$FUSION/Fusion/FusionAhrs.c" \
            ti_drivers_config:$G/ti_drivers_config.c ti_drivers_open_close:$G/ti_drivers_open_close.c ti_board_config:$G/ti_board_config.c \
            ti_board_open_close:$G/ti_board_open_close.c ti_dpl_config:$G/ti_dpl_config.c ti_pinmux_config:$G/ti_pinmux_config.c ti_power_clock_config:$G/ti_power_clock_config.c; do
  n="${pair%%:*}"; s="${pair#*:}"; OBJS="$OBJS o/$n.obj"
  echo "== $s" >> "$LOG"; uptime >> "$LOG"
  "$CG/bin/tiarmclang" -c $CF $DEF $INC "$s" -o "o/$n.obj" >> "$LOG" 2>&1 || { echo "compile failed: $s"; grep -E "error" "$LOG" | head; exit 1; }
done
LP="-Wl,-i$G -Wl,-i$SDK/source/kernel/nortos/lib -Wl,-i$SDK/source/drivers/lib -Wl,-i$SDK/source/board/lib -Wl,-i$CG/lib"
LIBS="-lnortos.am243x.r5f.ti-arm-clang.release.lib -ldrivers.am243x.r5f.ti-arm-clang.nortos.release.lib -lboard.am243x.r5f.ti-arm-clang.nortos.release.lib -llibc.a -llibsysbm.a"
"$CG/bin/tiarmclang" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--use_memset=fast -Wl,--use_memcpy=fast -Wl,--unused_section_elimination=on \
  $LP -Wl,-m="$OUT/fb.map" -o "$OUT/fb.out" $OBJS $LIBS "$G/linker.cmd" >> "$LOG" 2>&1 || { echo "link failed"; grep -iE "error|undefined|overflow|does not fit" "$LOG" | head -20; exit 1; }
CG_BIN="$CG/bin" python3 "$HERE/map_report.py" "$OUT/fb.map" "$TAG" "$P/logs" || exit 1
tail -1 "$P/logs/size-am243x-$TAG.txt"; echo "built $OUT/fb.out"
