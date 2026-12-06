#!/bin/bash
# Build Eclipse ThreadX 6.5.2 for the LP-AM243 (R5F core 0, RAM image) with TI Arm Clang 4.0.4 and the MCU+ SDK 12.01.00.33 (no-RTOS libraries).
# BUILD ONLY: never touches a probe or a board.
#   ports/threadx-am243/build.sh      -> $OUT/threadx.out, threadx.map, size.txt, build.log   (OUT default ./out-threadx)
# Env: OPT (default -O2), NOCHECK=1 (TX_DISABLE_ERROR_CHECKING), IRQSTACK (bytes, default 2048), MSRAM_LEN (hex, default 0x150000).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; TX="$REPO/third-party/threadx"; PORT="$TX/ports/cortex_r5/ac6"
OPT="${OPT:--O2}"; IRQSTACK="${IRQSTACK:-2048}"; MSRAM_LEN="${MSRAM_LEN:-0x150000}"
# Tools: SDK (or FRL_AM243_SDK), CG, SYSCFG override; otherwise found the way frl finds them (tools/frl/toolpath.py)
TP="$(cd "$(dirname "$0")/../.." && pwd)/tools/frl/toolpath.py"
SDK="${SDK:-${FRL_AM243_SDK:-}}"
if [ -z "$SDK" ]; then for r in "${FRL_TI_ROOT:-}" "$HOME/ti" /Applications/ti; do [ -n "$r" ] && [ -d "$r/mcu_plus_sdk_am243x_12_01_00_33" ] && { SDK="$r/mcu_plus_sdk_am243x_12_01_00_33"; break; }; done; fi
[ -d "$SDK" ] || { echo "MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK"; exit 2; }
CG="${CG:-$(python3 "$TP" ticlang --path --version 4.0.4)}" || exit 2
if [ -z "${SYSCFG:-}" ]; then SYSCFG_CLI="$(python3 "$TP" sysconfig --version 1.27.0)" || exit 2; SYSCFG="$(dirname "$SYSCFG_CLI")"; fi
OUT="${OUT:-$PWD/out-threadx}"; G="$OUT/gen"; B="$OUT"; mkdir -p "$B/o"
if [ ! -f "$G/linker.cmd" ]; then
  # TI's own CoreMark example configuration: 800 MHz, UART0 console, TIMER8 clock; no sources of ours in it
  rm -rf "$G"; mkdir -p "$G"
  "$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" \
    "$SDK/examples/benchmarks/coremark_benchmark/am243x-lp/r5fss0-0_nortos/example.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -5 "$G/sysconfig.log"; exit 1; }
fi
# Linker file: core 0 gets OCSRAM from 0x70080000 to the shared block; the IRQ-mode stack (ThreadX's system stack) grows to $IRQSTACK
sed -E "s/^__IRQ_STACK_SIZE = [0-9]+;/__IRQ_STACK_SIZE = $IRQSTACK;/; s/(MSRAM +: ORIGIN = 0x70080000 , LENGTH = )0x[0-9A-Fa-f]+/\1$MSRAM_LEN/" "$G/linker.cmd" > "$B/linker.cmd"
grep -q "LENGTH = $MSRAM_LEN" "$B/linker.cmd" && grep -q "__IRQ_STACK_SIZE = $IRQSTACK;" "$B/linker.cmd" || { echo "linker patch failed"; exit 1; }
# ARM state (-marm) for everything ThreadX or a thread runs: the port builds new thread frames in ARM state
CFA="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -g $OPT -ffunction-sections -fdata-sections -w"
CF="$CFA -mthumb"; CFARM="$CFA -marm"
DEF="-DSOC_AM243X -DOS_NORTOS"
TXDEF="-DTX_INCLUDE_USER_DEFINE_FILE"; [ "${NOCHECK:-0}" = 1 ] && TXDEF="$TXDEF -DTX_DISABLE_ERROR_CHECKING"
INC="-I$HERE/board -I$TX/common/inc -I$PORT/inc -I$CG/include/c -I$SDK/source -I$SDK/source/kernel/dpl/ -I$G"
cd "$B"; : > build.log; ok=1; OBJS=""
cc1() { o="$1"; shift; OBJS="$OBJS o/$o.obj"; echo "tiarmclang $*" >> build.log; "$CG/bin/tiarmclang" -c $DEF $INC "$@" -o "o/$o.obj" >> build.log 2>&1 || ok=0; }
for f in ti_drivers_config ti_drivers_open_close ti_board_config ti_board_open_close ti_dpl_config ti_pinmux_config ti_power_clock_config; do cc1 $f $CF "$G/$f.c"; done
cc1 main $CFARM $TXDEF "$HERE/board/main.c"
cc1 frl_vectors $CFARM $TXDEF "$HERE/board/frl_vectors.S"
# upstream's sample, unchanged; only its entry points are renamed so that board/main.c can run its own start-up and add test threads
cc1 sample $CFARM $TXDEF -Dmain=sample_main -Dtx_application_define=sample_application_define "$PORT/example_build/sample_threadx/sample_threadx.c"
for f in "$TX"/common/src/*.c; do n=$(basename "$f" .c); [ "$n" = tx_misra ] && continue; cc1 "tx_$n" $CFARM $TXDEF "$f"; done
for f in "$PORT"/src/*.S; do n=$(basename "$f" .S); case "$n" in tx_thread_fiq_*) continue;; esac; cc1 "port_$n" $CFARM $TXDEF "$f"; done
cc1 port_offset_check $CFARM $TXDEF "$PORT/src/tx_port_offset_check.c"
if [ $ok = 1 ]; then
  LP="-Wl,-i$G -Wl,-i$SDK/source/kernel/nortos/lib -Wl,-i$SDK/source/drivers/lib -Wl,-i$SDK/source/board/lib -Wl,-i$SDK/source/mathlib/lib -Wl,-i$CG/lib"
  LIBS="-lnortos.am243x.r5f.ti-arm-clang.release.lib -ldrivers.am243x.r5f.ti-arm-clang.nortos.release.lib -lmathlib.am243x.r5f.ti-arm-clang.nortos.release.lib -lboard.am243x.r5f.ti-arm-clang.nortos.release.lib -llibc.a -llibsysbm.a"
  "$CG/bin/tiarmclang" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--use_memset=fast -Wl,--use_memcpy=fast -Wl,--unused_section_elimination=on \
    $LP -Wl,-m="$B/threadx.map" -o "$B/threadx.out" $OBJS $LIBS "$B/linker.cmd" >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
echo "am243x threadx opt=$OPT nocheck=${NOCHECK:-0} irqstack=$IRQSTACK" > size.txt
"$CG/bin/tiarmsize" -A threadx.out | grep -E "^\.(text|rodata|data|bss|sysmem|stack) " >> size.txt
cat size.txt; echo "built $B/threadx.out"
