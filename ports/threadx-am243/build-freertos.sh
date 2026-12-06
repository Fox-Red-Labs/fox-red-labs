#!/bin/bash
# Build the FreeRTOS task-switch benchmark (board-freertos/switch_bench.c) for the LP-AM243 R5F core 0 with the SDK's FreeRTOS kernel
# compiled FROM SOURCE with flags of our choosing, so that it can be built with the same flags as the ThreadX image (build.sh).
# BUILD ONLY: never touches a probe or a board.
#   ports/threadx-am243/build-freertos.sh   -> $OUT/freertos.out, freertos.map, size.txt   (OUT default ./out-freertos)
# Env: OPT   optimisation flags (default -O2)         ISA  -marm (default) or -mthumb  (the ThreadX image must be -marm)
#      LTO=1 adds -flto to every object and the link   LATENCY=1 builds a private copy of the SDK's FreeRTOSConfig.h with
#      configOPTIMIZE_FOR_LATENCY 1 (stack-overflow check, run-time stats and stats formatting off); the SDK file is not changed.
# TI's own kernel library is built -Oz -flto -mthumb with the unmodified SDK config: OPT="-Oz" ISA=-mthumb LTO=1 reproduces those flags.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
OPT="${OPT:--O2}"; ISA="${ISA:--marm}"; LTO="${LTO:-0}"; LATENCY="${LATENCY:-0}"
# Tools: SDK (or FRL_AM243_SDK), CG, SYSCFG override; otherwise found the way frl finds them (tools/frl/toolpath.py)
TP="$(cd "$(dirname "$0")/../.." && pwd)/tools/frl/toolpath.py"
SDK="${SDK:-${FRL_AM243_SDK:-}}"
if [ -z "$SDK" ]; then for r in "${FRL_TI_ROOT:-}" "$HOME/ti" /Applications/ti; do [ -n "$r" ] && [ -d "$r/mcu_plus_sdk_am243x_12_01_00_33" ] && { SDK="$r/mcu_plus_sdk_am243x_12_01_00_33"; break; }; done; fi
[ -d "$SDK" ] || { echo "MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK"; exit 2; }
CG="${CG:-$(python3 "$TP" ticlang --path --version 4.0.4)}" || exit 2
if [ -z "${SYSCFG:-}" ]; then SYSCFG_CLI="$(python3 "$TP" sysconfig --version 1.27.0)" || exit 2; SYSCFG="$(dirname "$SYSCFG_CLI")"; fi
OUT="${OUT:-$PWD/out-freertos}"; G="$OUT/gen"; mkdir -p "$OUT/o"; cd "$OUT"
FR="$SDK/source/kernel/freertos"
if [ ! -f "$G/linker.cmd" ]; then
  # the SDK's own task_switch example configuration (same SOC, clock, MPU and memory layout as TI's prebuilt image); no sources of ours in it
  rm -rf "$G"; mkdir -p "$G"
  "$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" \
    "$SDK/examples/kernel/freertos/task_switch/am243x-lp/r5fss0-0_freertos/example.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -5 "$G/sysconfig.log"; exit 1; }
fi
CFGDIR="$FR/config/am243x/r5f"
if [ "$LATENCY" = 1 ]; then
  mkdir -p "$OUT/cfg"; sed -E 's/^(#define configOPTIMIZE_FOR_LATENCY +)\(0\)/\1(1)/' "$CFGDIR/FreeRTOSConfig.h" > "$OUT/cfg/FreeRTOSConfig.h"
  grep -q "configOPTIMIZE_FOR_LATENCY *(1)" "$OUT/cfg/FreeRTOSConfig.h" || { echo "config patch failed"; exit 1; }
  CFGDIR="$OUT/cfg"
fi
CFL="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -g $OPT -w"; [ "$LTO" = 1 ] && CFL="$CFL -flto"
INC="-I$CG/include/c -I$SDK/source -I$CFGDIR -I$FR/FreeRTOS-Kernel/include -I$FR/FreeRTOS-POSIX/include -I$FR/FreeRTOS-POSIX/include/private -I$FR/FreeRTOS-POSIX/FreeRTOS-Plus-POSIX/include -I$FR/FreeRTOS-POSIX/FreeRTOS-Plus-POSIX/include/portable -I$FR/FreeRTOS-Plus-CLI -I$FR/portable/TI_ARM_CLANG/ARM_CR5F -I$G"
DEF="-DSOC_AM243X -DOS_FREERTOS"
# the file list and search path of the SDK's own freertos library makefile (makefile.am243x.r5f.ti-arm-clang), minus nothing
FILES="boot_armv7r.c DebugP_shmLogWriter.c DebugP_shmLogReader.c DebugP_uartLogWriter.c DebugP_uartScanf.c DebugP_memTraceLogWriter.c DebugP_log.c TimerP.c HwiP_armv7r_vim.c MpuP_armv7r.c CacheP_armv7r.c CpuId_armv7r.c HeapP_internal.c printf.c AddrTranslateP.c PmuP_armv7r.c QueueP_nortos.c ClockP_freertos.c ClockP_freertos_r5.c SemaphoreP_freertos.c HwiP_armv7r_handlers_freertos.c HeapP_freertos.c DebugP_freertos.c DebugP_shmLogReader_freertos.c TaskP_freertos.c EventP_freertos.c MailboxP_freertos.c event_groups.c tasks.c timers.c queue.c list.c stream_buffer.c heap_3.c port.c boot_armv7r_asm.S HwiP_armv7r_asm.S MpuP_armv7r_asm.S CacheP_armv7r_asm.S CpuId_armv7r_asm.S PmuP_armv7r_asm.S HwiP_armv7r_vectors_freertos_asm.S HwiP_armv7r_handlers_freertos_asm.S Mutex_armv7r_asm.S portASM.S"
DIRS="$FR/../nortos/dpl/r5 $FR/../nortos/dpl/common $FR/dpl/common $FR/dpl/r5 $FR/FreeRTOS-Kernel $FR/FreeRTOS-Kernel/portable/MemMang $FR/portable/TI_ARM_CLANG/ARM_CR5F $FR/../nortos/dpl/r5/ti-arm-clang $FR/dpl/r5/ti-arm-clang"
: > build.log; ok=1; OBJS=""
cc1() { f="$1"; shift; n=$(basename "$f"); o="o/${n%.*}.obj"; OBJS="$OBJS $o"; echo "tiarmclang $*  $n" >> build.log; "$CG/bin/tiarmclang" -c $DEF $INC $CFL $ISA "$@" -o "$o" "$f" >> build.log 2>&1 || ok=0; }
for f in $FILES; do
  p=""; for d in $DIRS; do [ -f "$d/$f" ] && { p="$d/$f"; break; }; done
  [ -z "$p" ] && { echo "missing $f"; ok=0; continue; }
  case "$f" in *DebugP_log.c|*printf.c) cc1 "$p";; *) cc1 "$p";; esac
done
# the SDK's generated configuration files stay Thumb at the same -O level as build.sh (they run at start-up only)
for f in ti_drivers_config ti_drivers_open_close ti_board_config ti_board_open_close ti_dpl_config ti_pinmux_config ti_power_clock_config; do
  o="o/$f.obj"; OBJS="$OBJS $o"; "$CG/bin/tiarmclang" -c $DEF $INC -mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -mthumb -g $OPT -w "$G/$f.c" -o "$o" >> build.log 2>&1 || ok=0
done
cc1 "$HERE/board-freertos/switch_bench.c"
if [ $ok = 1 ]; then
  LP="-Wl,-i$G -Wl,-i$SDK/source/drivers/lib -Wl,-i$SDK/source/board/lib -Wl,-i$CG/lib"
  LIBS="-ldrivers.am243x.r5f.ti-arm-clang.freertos.release.lib -lboard.am243x.r5f.ti-arm-clang.freertos.release.lib -llibc.a -llibsysbm.a"
  LF=""; [ "$LTO" = 1 ] && LF="-flto"
  "$CG/bin/tiarmclang" $LF -mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--unused_section_elimination=on \
    $LP -Wl,-m="$OUT/freertos.map" -o "$OUT/freertos.out" $OBJS $LIBS "$G/linker.cmd" >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit|missing" build.log | head -20; exit 1; fi
echo "am243x freertos opt=$OPT isa=$ISA lto=$LTO latency=$LATENCY" > size.txt
"$CG/bin/tiarmsize" -A freertos.out | grep -E "^\.(text|rodata|data|bss|sysmem|stack) " >> size.txt
cat size.txt; echo "built $OUT/freertos.out"
