#!/bin/bash
# Build bare-metal CoreMark for one board with TI Arm Clang. BUILD ONLY: never touches a probe or a board.
#   ./build_coremark.sh <board> [O3 O2 Os Oz]     board: mspm0g3519 | mspm0g5187 | mspm33c321a | cc2755p10 | cc2340r5 (levels O3, Oz; see its case below)
#   CLK=32 ./build_coremark.sh mspm0g5187         the 32 MHz clock instead of the default (80 MHz on the two MSPM0 boards, 160 MHz on the MSPM33)
# Clock: TI's own SysConfig example for the board, copied from your SDK and not edited. 80 MHz: sysctl_mclk_syspll (G3519, G5187).
# 32 MHz: gpio_toggle_output (G3519, G5187) or driverlib/empty (MSPM33). 160 MHz: driverlib/sysctl_mclk_syspll (MSPM33).
# CoreMark source: the unmodified EEMBC files in third-party/coremark (licence: third-party/coremark/LICENSE.md). The port is
# mspm0l1306/bench/coremark/core_portme.* and main.c (Cortex-M0+: SysTick counts CPU cycles), or ./mspm33c321a/ (Cortex-M33: DWT
# cycle counter). Iterations are set so a timed run lasts more than 10 seconds, as CoreMark's rules ask: 3000 at 80 MHz, 1500 at 32 MHz
# on the MSPM0 boards, 9000 at 160 MHz and 1600 at 32 MHz on the MSPM33. ITERATIONS=<n> overrides.
# Output: $CM_OUT/<board>/build-<opt>-<clk>/coremark.out and coremark.map (default CM_OUT is ./out/coremark).
# Tools are found the way frl finds them (TI's install folders, or FRL_MSPM0_SDK, FRL_MSPM33_SDK, FRL_TICLANG, FRL_SYSCONFIG).
# SDKs: MSPM0 SDK 2.11.00.07, MSPM33 SDK 1.04.00.00; compiler TI Arm Clang 5.1.1.LTS; SysConfig 1.28.0 (another version found is used, with a note).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
BOARD="${1:?board: mspm0g3519 mspm0g5187 mspm33c321a cc2755p10 cc2340r5 am13e230}"; shift
# LP-AM13E230 (written 2026-12-20; this only builds): ./build_coremark.sh am13e230 [O3 O2 Os Oz] -> $AM13_OUT/coremark-<opt>/coremark.out (default ./out/am13e230).
# AM13E2x SDK 26.01.00.03, 200 MHz from TI's own SysConfig example, 9,000 iterations. The port files are the lab's am13e230/bench/coremark/.
if [ "$BOARD" = am13e230 ]; then exec "$(cd "$(dirname "$0")" && pwd)/../am13-run/build_am13.sh" coremark "$@"; fi
LEVELS="${*:-O3}"
CM="$REPO/third-party/coremark"
case "$BOARD" in cc2755p10|cc2340r5)
  # LP-EM-CC2755P10 (Cortex-M33F, 96 MHz) and LP-EM-CC2340R5 (Cortex-M0+, 48 MHz): the lab's bare-metal CoreMark, <board>/baremetal, built by
  # its own run.sh with --build-only (no probe, no serial port, no UniFlash needed), F3 SDK 9.21.00.36, TI Arm Clang 5.1.1.LTS, SysConfig.
  # This only builds. Written 2026-12-20; README.md says which of its images ran on a board that day. Levels: O3 (the rows; default) and Oz. The port is <board>/baremetal/coremark
  # (SysTick counts CPU cycles; the report goes to the backchannel UART), iterations as the rows: 5000 (CC2755P10), 2000 (CC2340R5).
  # Output: $CM_OUT/<board>/build-<level>/ (bench.hex, bench.out, bench.map) and $CM_OUT/<board>/results/build-<level>.txt.
  OUT="${CM_OUT:-$PWD/out/coremark}/$BOARD"; mkdir -p "$OUT/results"; rc=0
  for O in ${*:-O3}; do
    S="$OUT/build-$O"; [ "$BOARD" = cc2755p10 ] && S="$OUT/src/coremark/build-$O" || S="$REPO/$BOARD/baremetal/build-$O"
    RUN="$OUT/src" CM_RESULTS="$OUT/results" "$REPO/$BOARD/baremetal/run.sh" "$O" --build-only > "$OUT/results/run-sh-$O.log" 2>&1 || { echo "BUILD FAILED: $BOARD -$O (see $OUT/results/run-sh-$O.log)"; rc=1; continue; }
    rm -rf "$OUT/build-$O"; mkdir -p "$OUT/build-$O"; cp "$S/bench.hex" "$S/bench.out" "$S/bench.map" "$OUT/build-$O/"
    echo "$BOARD -$O: $(grep -E '^ +(FLASH|SRAM) ' "$OUT/results/build-$O.txt" | awk '{printf "%s used 0x%s  ", $1, $4}') sha256 $(shasum -a 256 "$OUT/build-$O/bench.hex" | cut -c1-16)"
    [ "$BOARD" = cc2340r5 ] && rm -rf "$S"
  done
  exit $rc;;
esac
case "$BOARD" in
mspm0g3519) FAM=mspm0-cc; LP=LP_MSPM0G3519; START=startup_mspm0g351x_ticlang.c; CLK="${CLK:-80}";;
mspm0g5187) FAM=mspm0-cc; LP=LP_MSPM0G5187; START=startup_mspm0g518x_ticlang.c; CLK="${CLK:-80}";;
mspm33c321a) FAM=mspm33-cc; LP=LP_MSPM33C321A; CLK="${CLK:-160}";;
*) echo "unknown board $BOARD"; exit 2;;
esac
TOOLPATHS_FAMILY=$FAM; . "$REPO/tools/frl/toolpaths.sh"        # sets SDK and CC
SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
OUT="${CM_OUT:-$PWD/out/coremark}/$BOARD"; G="$OUT/gen-$CLK"; rm -rf "$G"; mkdir -p "$G"
if [ "$FAM" = mspm0-cc ]; then
  case "$CLK" in 80) EX=sysctl_mclk_syspll; IT=3000;; 32) EX=gpio_toggle_output; IT=1500;; *) echo "CLK must be 80 or 32"; exit 2;; esac
  EXD="$SDK/examples/nortos/$LP/driverlib/$EX"; SRCSYS="$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$START"
  ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"; PORT="$REPO/mspm0l1306/bench/coremark"; STACK=4096
  PORTSRC="$PORT/core_portme.c $PORT/main.c"; EXTRA="-I$PORT -I$CM -DHAS_FLOAT=0"
else
  case "$CLK" in 160) EX=sysctl_mclk_syspll; IT=9000;; 32) EX=empty; IT=1600;; *) echo "CLK must be 160 or 32"; exit 2;; esac
  EXD="$SDK/examples/nortos/$LP/driverlib/$EX"; STACK=8192
  ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"; PORT="$HERE/mspm33c321a"
  PORTSRC="$PORT/core_portme.c $PORT/main.c"; EXTRA="-I$CM -I$PORT -DCM_LOG_SIZE=2048 -DCPU_HZ=${CLK}000000u -DBOARD_HEADER=\\\"ti_msp_dl_config.h\\\""
  LINKSRC="$EXD/ticlang/device_linker.cmd"
fi
IT="${ITERATIONS:-$IT}"
cp "$EXD"/*.syscfg "$G/" || { echo "no $EX example for $LP in the SDK"; exit 2; }
SC="$(ls "$G"/*.syscfg | head -1)"
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$SC" > "$G/sysconfig.log" 2>&1 || { echo "SysConfig failed: $G/sysconfig.log"; exit 1; }
if [ "$FAM" = mspm33-cc ]; then
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --listGeneratedFiles --listReferencedFiles --output "$G" "$SC" > "$G/files.txt" 2>> "$G/sysconfig.log"
  sed "s/--stack_size=256/--stack_size=$STACK/" "$LINKSRC" > "$G/device_linker.cmd"
  GENC="$(grep '\.c$' "$G/files.txt" | sed "s|^\([^/]\)|$G/\1|")"
else
  GENC="$G/ti_msp_dl_config.c $SRCSYS"
  sed -E "s/--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > "$G/device_linker.stack.cmd"; mv "$G/device_linker.stack.cmd" "$G/device_linker.cmd"
fi
grep -h "define CPU\(CLK\)\?_FREQ" "$G/ti_msp_dl_config.h"
rc=0
for O in $LEVELS; do
  B="$OUT/build-$O-$CLK"; rm -rf "$B"; mkdir -p "$B"; ( cd "$B" || exit 1
    echo "#define COMPILER_FLAGS \"-$O $ARCH, bare metal, clock $CLK MHz\"" > flags.h
    echo "#define COMPILER_VERSION \"TI Arm Clang 5.1.1.LTS\"" >> flags.h
    CF="-$O $ARCH @$G/device.opt -I$G -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall $EXTRA -DITERATIONS=$IT -DPERFORMANCE_RUN=1 -include flags.h"
    for f in $CM/core_list_join.c $CM/core_matrix.c $CM/core_state.c $CM/core_util.c $PORTSRC $GENC; do
      eval "\"$CC/bin/tiarmclang\" $CF -c \"$f\" -o \"$(basename "${f%.c}").o\"" || exit 1; done
    eval "\"$CC/bin/tiarmclang\" $CF -Dmain=coremark_main -c \"$CM/core_main.c\" -o core_main.o" &&
    "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" \
      -Wl,-m,coremark.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o coremark.out > link.log 2>&1 &&
    echo "$BOARD -$O at $CLK MHz, $IT iterations: $(grep -E '^ +(FLASH|SRAM[A-Z0-9_]*) +[0-9a-f]{8} ' coremark.map | awk '{printf "%s used 0x%s  ", $1, $4}')" ) || { echo "BUILD FAILED: $BOARD -$O (see $B/link.log)"; rc=1; }
done
exit $rc
