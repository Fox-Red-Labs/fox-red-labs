#!/bin/bash
# Build the control-loop rate program for one board. BUILD ONLY: never touches a probe or a board.
#   ./build_control.sh <board> [O2 O3 Os]
#   board: mspm0g3519 | mspm0g5187 | mspm0g3507 | mspm0l1306 | mspm33c321a | f2800137 | cc2755p10 | cc2340r5   (the other boards: see README.md)
# Variant built: sw, the C library's floating-point math, the rows' main variant. The MATHACL (hw) and fixed-point (iq)
# variants are not here.
# SysConfig makes the clock and peripheral file from boards/ctrl_<chip>.syscfg, using your SDK's own generator; nothing is
# edited by hand. Tools are found the way frl finds them (TI's install folders, or FRL_MSPM0_SDK, FRL_SYSCONFIG, FRL_TICLANG).
# Output: $CTRL_OUT/<board>/build-<opt>/ctrl.out, ctrl.map, ctrl.bin (default CTRL_OUT is ./out/control).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
BOARD="${1:?board: mspm0g3519 mspm0g5187 mspm0g3507 mspm0l1306 mspm33c321a f2800137}"; shift
LEVELS="${*:-O2 O3 Os}"
if [ "$BOARD" = cc2755p10 ] || [ "$BOARD" = cc2340r5 ]; then
  # LP-EM-CC2755P10 (Cortex-M33, 96 MHz) and LP-EM-CC2340R5 (Cortex-M0+, 48 MHz): the lab's foc bench test, -O2 (the rows), -O3, -Os,
  # code in flash, F3 SDK 9.21.00.36, TI Arm Clang 5.1.1.LTS. This only builds. Written 2026-12-20; README.md says which of its images ran on a board that day. The program
  # is cc2340r5/bench/tests/foc (main.c + this folder's foc.c in its original bytes, the build checks the SHA-1); it prints the 48-word
  # `fom` array on the UART, which run_control.py decodes. Output: $CTRL_OUT/<board>/build-<opt>/image.hex (and image.out, image.map).
  OUT="${CTRL_OUT:-$PWD/out/control}/$BOARD"; rc=0; mkdir -p "$OUT"
  for O in $LEVELS; do
    CC_BENCH_OUT="$OUT/ccbench" "$REPO/portability/boards/build_cc_bench.sh" "$BOARD" foc "foc-$O" > "$OUT/build-$O.log" 2>&1 || true
    S="$OUT/ccbench/$BOARD/out/foc-$O"
    if [ -f "$S/image.hex" ] && [ -f "$S/ccfg.txt" ]; then
      rm -rf "$OUT/build-$O"; cp -R "$S" "$OUT/build-$O"
      echo "$BOARD -$O: $(awk -F, -v o="$O" '$2=="foc" && $3==o {printf "flash %s B, RAM %s B", $5, $6}' "$OUT/ccbench/$BOARD/out/images.csv") sha256 $(shasum -a 256 "$OUT/build-$O/image.hex" | cut -c1-16)"
    else echo "BUILD FAILED: $BOARD -$O (see $OUT/build-$O.log)"; rc=1; fi
  done
  exit $rc
fi
if [ "$BOARD" = f2800137 ]; then
  # LAUNCHXL-F2800137, TI C2000 compiler, no SysConfig (TI's device.c sets the 120 MHz clock). Code in flash, -O2.
  #   ./build_control.sh f2800137 [sw|tmu]    sw: C library float (the 209.42 kHz row); tmu: --tmu_support=tmu0 --fp_mode=relaxed (301.51 kHz)
  C2K="$(python3 "$REPO/tools/frl/toolpath.py" c2000ware --path)" || exit 2
  CGT="$(python3 "$REPO/tools/frl/toolpath.py" c2000_cgt --path)" || exit 2
  X=""; for V in ${*:-sw tmu}; do
    case "$V" in sw) X="";; tmu) X="--tmu_support=tmu0 --fp_mode=relaxed";; *) echo "variant sw or tmu"; exit 2;; esac
    B="${CTRL_OUT:-$PWD/out/control}/$BOARD/build-flash-$V"; rm -rf "$B"; mkdir -p "$B"; ( cd "$B" || exit 1
      CF="--opt_level=2 -v28 -ml -mt --float_support=fpu32 --abi=eabi --symdebug:dwarf --define=_LAUNCHXL_F2800137 --define=CPU1 --define=_FLASH \
 -I$HERE/c2000 -I$HERE -I$HERE/../fom -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib -I$CGT/include --diag_suppress=10063 $X"
      echo "#define COMPILER_FLAGS \"--opt_level=2 -v28 -ml -mt --float_support=fpu32 $X, FLASH\"" > flags.h
      for f in "$HERE/c2000/main.c" "$HERE/foc.c" "$C2K/device_support/f280013x/common/source/device.c" "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"; do
        "$CGT/bin/cl2000" $CF --preinclude=flags.h -c "$f" --output_file="$(basename "${f%.*}").obj" 2>&1 | grep -E "error|fatal" && exit 1
      done
      "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=0x1400 --heap_size=0 -i"$CGT/lib" --reread_libs --rom_model \
        -m bench.map -o bench.out *.obj "$HERE/c2000/bench_flash.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a > link.log 2>&1 || { tail -20 link.log; exit 1; }
      "$CGT/bin/hex2000" --memwidth=16 --romwidth=16 --ti_txt -o ctrl.txt bench.out > /dev/null 2>&1
      echo "$BOARD -$V: $(grep -E '^ +(RAM|FLASH)' bench.map | awk '{printf "%s used %s  ", $1, $4}') sha256 $(shasum -a 256 ctrl.txt | cut -c1-16)" ) || { echo "BUILD FAILED: $BOARD -$V"; exit 1; }
  done
  exit 0
fi
if [ "$BOARD" = mspm33c321a ]; then
  # TI's own hsadc_triggered_by_timer_event example, with our SysConfig file and program in place of its two. Needs make.
  # The row is -O2; the Makefile's -O2 is replaced by the level asked for. Output: .../build-<opt>/ticlang/*.out
  TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"        # SDK = MSPM33 SDK, CC = TI Arm Clang
  SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
  OUT="${CTRL_OUT:-$PWD/out/control}/$BOARD"; EX=hsadc_triggered_by_timer_event; rc=0
  for O in ${*:-O2}; do
    B="$OUT/build-$O"; rm -rf "$B"; mkdir -p "$OUT"; cp -R "$SDK/examples/nortos/LP_MSPM33C321A/driverlib/$EX" "$B" || exit 2
    cp "$HERE/mspm33c321a/ctrl.syscfg" "$B/$EX.syscfg"; cp "$HERE/mspm33c321a/main_fom.c" "$B/$EX.c"
    cp "$HERE/foc.c" "$HERE/foc.h" "$HERE/../coremark/mspm33c321a/m33_timer.h" "$HERE/../fom/fom.h" "$B/"
    sed -i '' "s/-O2/-$O/" "$B/ticlang/makefile"
    make -C "$B/ticlang" MSPM33_SDK_INSTALL_DIR="$SDK" SYSCONFIG_TOOL="$SYSCFG" TICLANG_ARMCOMPILER="$CC" GCC_ARMCOMPILER= > "$B/build.log" 2>&1 \
      || { echo "BUILD FAILED: $BOARD -$O (see $B/build.log)"; rc=1; continue; }
    "$CC/bin/tiarmobjcopy" -O binary "$B/ticlang/$EX.out" "$B/ctrl.bin"
    echo "$BOARD -$O: built, $(grep -E '^ +FLASH ' "$B"/ticlang/*.map | awk '{printf "%s used 0x%s", $1, $4}'), sha256 $(shasum -a 256 "$B/ctrl.bin" | cut -c1-16)"
  done
  exit $rc
fi
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
case "$BOARD" in
mspm0g3519) CHIP=g3519; MAIN="$HERE/mspm0g/main.c"; START=startup_mspm0g351x_ticlang.c; STACKFROM=512; STACK=2048;;
mspm0g5187) CHIP=g5187; MAIN="$HERE/mspm0g/main.c"; START=startup_mspm0g518x_ticlang.c; STACKFROM=512; STACK=2048;;
mspm0g3507) CHIP=g3507; MAIN="$HERE/mspm0g/main.c"; START=startup_mspm0g350x_ticlang.c; STACKFROM=512; STACK=2048;;
mspm0l1306) CHIP=l1306; MAIN="$HERE/mspm0l1306/main.c"; START=startup_mspm0l130x_ticlang.c; STACKFROM=256; STACK=1024;;
*) echo "unknown board $BOARD"; exit 2;;
esac
. "$REPO/tools/frl/toolpaths.sh"                      # sets SDK (MSPM0 SDK) and CC (TI Arm Clang)
SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig)" || exit 2
OUT="${CTRL_OUT:-$PWD/out/control}/$BOARD"; G="$OUT/gen"; rm -rf "$G"; mkdir -p "$G"
cp "$HERE/boards/ctrl_$CHIP.syscfg" "$G/" || exit 2
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/ctrl_$CHIP.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SysConfig failed: $G/sysconfig.log"; exit 1; }
grep -h "define CPUCLK_FREQ" "$G/ti_msp_dl_config.h"
sed "s/--stack_size=$STACKFROM/--stack_size=$STACK/" "$G/device_linker.cmd" > "$G/device_linker_stack.cmd"
rc=0
for O in $LEVELS; do
  B="$OUT/build-$O"; rm -rf "$B"; mkdir -p "$B"; ( cd "$B" || exit 1
    CF="-$O $ARCH @$G/device.opt -I$HERE -I$HERE/../fom -I$HERE/../irq-latency -I$G -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall"
    "$CC/bin/tiarmclang" $CF -c "$MAIN" -o main.o &&
    "$CC/bin/tiarmclang" $CF -c "$HERE/foc.c" -o foc.o &&
    "$CC/bin/tiarmclang" $CF -c "$G/ti_msp_dl_config.c" -o ti_msp_dl_config.o &&
    "$CC/bin/tiarmclang" $CF -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$START" -o startup.o &&
    "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker_stack.cmd" \
      -Wl,-m,ctrl.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o ctrl.out > link.log 2>&1 &&
    "$CC/bin/tiarmobjcopy" -O binary ctrl.out ctrl.bin &&
    echo "$BOARD -$O: $(grep -E '^ +(FLASH|SRAM[A-Z0-9_]*) +[0-9a-f]{8} ' ctrl.map | awk '{printf "%s used 0x%s  ", $1, $4}') sha256 $(shasum -a 256 ctrl.bin | cut -c1-16)" ) || { echo "BUILD FAILED: $BOARD -$O (see $B/link.log)"; rc=1; }
done
exit $rc
