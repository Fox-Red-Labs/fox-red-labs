#!/bin/bash
# Build the Cortex-M33 fault example. BUILD ONLY: never touches a probe or a board.
#   bash build.sh <qemu-an505|mspm33c321a|am13e230> [O1|O2|Os]     -> out-work/m33-<board>-<opt>/crashdump.out
# Needs TI Arm Clang; the boards also need their SDK (MSPM33 SDK, or AM13_SDK=<folder>) and SysConfig 1.28.0.
set -euo pipefail
H="$(cd "$(dirname "$0")" && pwd)"; K="$(cd "$H/../.." && pwd)"; R="$(cd "$K/../.." && pwd)"; B="${1:?board}"; O="${2:-O1}"
tp() { python3 "$R/tools/frl/toolpath.py" "$@"; }
CC="$(tp ticlang --path)"; D="$K/out-work/m33-$B-$O"; G="$D/gen"; mkdir -p "$D/o" "$G"; rm -f "$D"/o/*; LOG="$D/build.log"; : > "$LOG"
b() { echo "$*" >> "$LOG"; "$@" >> "$LOG" 2>&1 || { echo "FAILED: ${*: -1}"; grep -iE "error|undefined|fit" "$LOG" | head -12; exit 1; }; }
A="-mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"; I=""; LIBS=""; START=""; CMD="$D/linker.cmd"
case "$B" in
qemu-an505) START="$H/$B/startup.c"; CMD="$H/$B/linker.cmd";;
mspm33c321a)
  SDK="$(tp mspm33_sdk --path)"; b "$(tp sysconfig --version 1.28.0)" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$R/ports/sensor-fusion-bench/boards/mspm33c321a/fusion.syscfg"
  I="@$G/device.opt -I$G -I$SDK/source -I$SDK/source/third_party/CMSIS/Core/Include"; CFG="$G/ti_msp_dl_config.c"
  START="$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c"; LIBS="-l$G/device.cmd.genlibs -L$SDK/source"
  # the kit's block gets its own 1 kB at the top of RAM, above the stack
  sed -E 's/^--stack_size=.*/--stack_size=1024/; s/^( *SRAM .*length = )0x0003FFFF/\10x0003F800\n    CRASHRAM (RW) : origin = 0x3003F800, length = 0x400/; s/^( *)\.stack .*/\1.stack : > SRAM (HIGH), START(__stack_low)\n\1.TI.noinit : type = NOINIT > CRASHRAM/' "$G/device_linker.cmd" > "$CMD";;
am13e230)
  SDK="${AM13_SDK:-/Applications/ti/am13e230x_sdk_26_01_00_03}"; U="$R/ports/uart-update-am13"; C13="$SDK/ti_sdk_config/am13e230x/default"; A="$A -march=armv8.1-m.main+cdecp0"
  sed 's/921600/115200/g' "$U/app/app.syscfg" > "$D/crashdump.syscfg"; b "$(tp sysconfig --version 1.28.0)" --product "$SDK/.metadata/product.json" --output "$G" "$D/crashdump.syscfg"
  S="$SDK/source"; for d in "$S/compiler/m33_ti_arm_clang" "$S/device/am13e230x/include" "$S/device/am13e230x/include/hw" "$C13/device_support/include" "$S/arch/include" "$S/arch/m33/include" "$C13/arch_cfg" "$C13/arch_cfg/m33" \
    "$S/cmsis/Core/Include" "$S/driverlib/am13e230x" "$S/utils/log/include" "$C13/utils_cfg" "$S" "$SDK/examples/empty/am13e230x_lp" "$G"; do I="$I -I$d"; done
  CFG="$G/ti_sdk_dl_config.c"; LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release"; for l in ti_sdk arch_ti_sdk driverlib_ti_sdk utils_nortos_ti_sdk; do LIBS="$LIBS -llib${l}_cfg_default_m33_ti_arm_clang.a"; done; LIBS="$LIBS -llibam13e230x_m33_ti_arm_clang.a"
  sed -E 's/@IMG@/0x0/; s/LENGTH = 0x1F800/LENGTH = 0x20000/; s/stack_size=0x1000/stack_size=1024/; s/^( *RAM_S .*LENGTH = )0x17F00/\10x17C00\n    CRASHRAM : ORIGIN = 0x20017C00, LENGTH = 0x400/; s/^( *)\.stack .*/\1.stack : > RAM_S (HIGH), START(__stack_low)\n\1.TI.noinit : type = NOINIT > CRASHRAM/' "$U/app/app.cmd.in" | sed 's/@IMG@/0x0/' > "$CMD";;
*) echo "board? qemu-an505 mspm33c321a am13e230"; exit 2;;
esac
C="$CC/bin/tiarmclang"; F="$A -std=gnu11 -gdwarf-3 -Wall -Wno-infinite-recursion -ffunction-sections -I$K/crashdump -I$H/$B $I"
b "$C" $F -Os -c "$K/crashdump/crashdump.c" -o "$D/o/crashdump.o"
b "$C" $F "-$O" -c "$H/faults.c" -o "$D/o/faults.o"
[ -z "$START" ] || b "$C" $F -O2 -w -c "$START" -o "$D/o/startup.o"
[ -z "${CFG:-}" ] || b "$C" $F -O2 -w -c "$CFG" -o "$D/o/cfg.o"
python3 "$K/board/gen_build_id.py" "$D/build_id.c" "$CMD" "$D"/o/*.o
b "$C" $F -Os -c "$D/build_id.c" -o "$D/o/build_id.o"
b "$C" $A -Wl,-u,_c_int00 "$D"/o/*.o $LIBS -Wl,--unused_section_elimination=on -Wl,--diag_suppress=10063 -Wl,--reread_libs "$CMD" -Wl,-m,"$D/crashdump.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$D/crashdump.out"
"$CC/bin/tiarmsize" "$D/o/crashdump.o" "$D/crashdump.out" | sed "s#$D/##" | tee "$D/size.txt"
awk '/^MEMORY CONFIGURATION/{f=1;next} /^SEGMENT ALLOCATION MAP/{f=0} f && $2 ~ /^[0-9a-f]{8}$/ && $4!="00000000"{print "  " $1, $2, "used", $4}' "$D/crashdump.map"
"$CC/bin/tiarmnm" "$D/crashdump.out" | grep -E " (HardFault_Handler|NMI_Handler|Default_Handler|crashdump_state|__stack_low)$"
