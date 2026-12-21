#!/bin/bash
# Build the interrupt-latency timing image for one MSPM0 board with TI Arm Clang. BUILD ONLY: never touches a probe or a board.
#   ./build_irq.sh <board> [O3 O2 Os]     board: mspm0c1104 | mspm0g3519 | mspm0l2228 | mspm0g5187 | mspm0g3507 | mspm0l1306
# The clock file is TI's own SysConfig example for the board, copied from your SDK: sysctl_mclk_syspll (80 MHz) on the G3507, G3519 and
# G5187, gpio_toggle_output (24 MHz on the C1104, 32 MHz on the L1306 and L2228) on the others. Nothing is edited, except on the G3519 (see below).
# The source is irq_timing.c with boards/<board>.h; the L1306 builds the program that ships in mspm0l1306/bench/timing/main.c.
# Output: $IRQ_OUT/<board>/build-<opt>/timing.out and timing.map (default IRQ_OUT is ./out/irq). The rows use the three levels -O3 -O2 -Os.
# IRQ_CFLAGS adds compiler options, for example IRQ_CFLAGS=-DHANDLER_ALIGN=8 to start the handler on a multiple of 8 (irq_timing.c says why).
# Tools are found the way frl finds them (TI's install folders, or FRL_MSPM0_SDK, FRL_TICLANG, FRL_SYSCONFIG).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
BOARD="${1:?board: mspm0c1104 mspm0g3519 mspm0l2228 mspm0g5187 mspm0g3507 mspm0l1306}"; shift
LEVELS="${*:-O3 O2 Os}"
case "$BOARD" in
mspm0c1104) LP=LP_MSPM0C1104; EX=gpio_toggle_output; START=startup_mspm0c110x_ticlang.c; SRC="$HERE/irq_timing.c";;
mspm0g3519) LP=LP_MSPM0G3519; EX=sysctl_mclk_syspll; START=startup_mspm0g351x_ticlang.c; SRC="$HERE/irq_timing.c";;
mspm0g5187) LP=LP_MSPM0G5187; EX=sysctl_mclk_syspll; START=startup_mspm0g518x_ticlang.c; SRC="$HERE/irq_timing.c";;
mspm0g3507) LP=LP_MSPM0G3507; EX=sysctl_mclk_syspll; START=startup_mspm0g350x_ticlang.c; SRC="$HERE/irq_timing.c";;
mspm0l2228) LP=LP_MSPM0L2228; EX=gpio_toggle_output; START=startup_mspm0l222x_ticlang.c; SRC="$HERE/irq_timing.c";;
mspm0l1306) LP=LP_MSPM0L1306; EX=gpio_toggle_output; START=startup_mspm0l130x_ticlang.c; SRC="$REPO/mspm0l1306/bench/timing/main.c";;
*) echo "unknown board $BOARD"; exit 2;;
esac
. "$REPO/tools/frl/toolpaths.sh"                      # sets SDK and CC
SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig)" || exit 2
OUT="${IRQ_OUT:-$PWD/out/irq}/$BOARD"; G="$OUT/gen"; rm -rf "$G"; mkdir -p "$G"
cp "$SDK/examples/nortos/$LP/driverlib/$EX/$EX.syscfg" "$G/" || { echo "no $EX example for $LP in the SDK"; exit 2; }
# G3519 only: the example's wait for the clock-good flags (validateClkStatus = true) did not end on this board on 2026-12-20 (cause not found); the wait is turned off, the PLL and clock settings are untouched.
[ "$BOARD" = mspm0g3519 ] && sed -i.orig 's/^SYSCTL.validateClkStatus *= *true;/SYSCTL.validateClkStatus = false;/' "$G/$EX.syscfg"
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/$EX.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SysConfig failed: $G/sysconfig.log"; exit 1; }
grep -h "define CPUCLK_FREQ" "$G/ti_msp_dl_config.h"
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
mkdir -p "$OUT/inc"; echo "#include \"$HERE/boards/$BOARD.h\"" > "$OUT/inc/board.h"
rc=0
for O in $LEVELS; do
  B="$OUT/build-$O"; rm -rf "$B"; mkdir -p "$B"; ( cd "$B" || exit 1
    CF="-$O $ARCH ${IRQ_CFLAGS:-} @$G/device.opt -I$G -I$OUT/inc -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall"
    "$CC/bin/tiarmclang" $CF -c "$SRC" -o main.o &&
    "$CC/bin/tiarmclang" $CF -c "$G/ti_msp_dl_config.c" -o ti_msp_dl_config.o &&
    "$CC/bin/tiarmclang" $CF -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$START" -o startup.o &&
    "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" \
      -Wl,-m,timing.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o timing.out > link.log 2>&1 &&
    echo "$BOARD -$O: $(grep -E '^ +(FLASH|SRAM[A-Z0-9_]*) +[0-9a-f]{8} ' timing.map | awk '{printf "%s used 0x%s  ", $1, $4}')" ) || { echo "BUILD FAILED: $BOARD -$O (see $B/link.log)"; rc=1; }
done
exit $rc
