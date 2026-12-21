#!/bin/bash
# Build the 256-point FFT program for one board. BUILD ONLY: never touches a probe or a board.
#   ./build_fft.sh <board> [variants]
#   board: mspm0g3519 | mspm0g5187 | mspm0l1306 | mspm33c321a | f2800137 | cc2755p10 | cc2340r5 | cc35x1   (the other boards: see README.md)
#   variants: MSPM0 boards: main (q15 and q31 FFTs, plus the other tests) and f32 (the float FFT alone); default both. -O3.
#             mspm33c321a: one image holding every test (variant name tb). -O3.
#             f2800137: ram and flash (code in RAM, code in flash); default both. -O2, as the rows.
# SysConfig makes the clock and peripheral files from the board's .syscfg file, using your SDK's own generator; nothing is
# edited by hand. Tools are found the way frl finds them (TI's install folders, or FRL_MSPM0_SDK, FRL_MSPM33_SDK,
# FRL_SYSCONFIG, FRL_TICLANG, FRL_C2000WARE, FRL_C2000_CGT).
# Output: $FFT_OUT/<board>/<variant>/ (default FFT_OUT is ./out/fft). Each build prints the flash and RAM it uses, in bytes, and
# the first 16 hex digits of the SHA-256 of the image bytes (fft.bin; on the F2800137, fft.txt, the TI-TXT dump of the loaded sections).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
BOARD="${1:?board: mspm0g3519 mspm0g5187 mspm0l1306 mspm33c321a f2800137 am13e230}"; shift
# LP-AM13E230 (written 2026-12-20; this only builds): ./build_fft.sh am13e230 [O3] -> $AM13_OUT/fft-<opt>/fft.out (default ./out/am13e230).
# The shared tb_fft.c, the AM13E230 harness am13e230/bench/tb/tb.c, CMSIS-DSP 1.10.0 prebuilt in the AM13E2x SDK 26.01.00.03, -O3, 200 MHz.
if [ "$BOARD" = am13e230 ]; then exec "$(cd "$(dirname "$0")" && pwd)/../am13-run/build_am13.sh" fft "$@"; fi
OUTROOT="${FFT_OUT:-$PWD/out/fft}"
hex() { echo $((16#$1)); }
used() { # used <map file> <names regex>: bytes used, summed over the memory regions that match
  grep -E "^ +($2) +[0-9a-f]{8} " "$1" | awk '{print $4}' | while read -r h; do hex "$h"; done | awk '{s+=$1} END{printf "%d", s}'; }
sha() { shasum -a 256 "$1" | cut -c1-16; }

if [ "$BOARD" = cc35x1 ]; then
  # LP-EM-CC35X1 (Cortex-M33F, 160 MHz, CMSIS-DSP arm_cortexM33_math.a from the MSPM33 SDK): the shared test cc2340r5/bench/tests/fft/main.c
  # under FreeRTOS in a copy of TI's drivers/uart2echo example (no Wi-Fi: the image does not start the radio), -O3, Wi-Fi SDK 10.20.00.39,
  # TI Arm Clang 5.1.1.LTS, signed with the Wi-Fi Toolbox's image builder. This only builds. Written 2026-12-20; README.md says which of its images ran on a board that day.
  # Output: $FFT_OUT/cc35x1/fft-O3/ex/freertos/ticlang/ (uart2echo.out, toolbox/tool_settings.json); run_fft.py cc35x1 takes the fft-O3 folder.
  mkdir -p "$OUTROOT/cc35x1"; RUN="$OUTROOT/cc35x1" bash "$REPO/cc35x1/bench/speed/build_fft.sh" O3; exit $?
fi
if [ "$BOARD" = cc2755p10 ] || [ "$BOARD" = cc2340r5 ]; then
  # LP-EM-CC2755P10 (Cortex-M33F, 96 MHz, CMSIS-DSP arm_cortexM33_math.a from the MSPM33 SDK) and LP-EM-CC2340R5 (Cortex-M0+, 48 MHz,
  # arm_cortexM0l_math.a from the MSPM0 SDK): the lab's fft bench test cc2340r5/bench/tests/fft (the shared test file with the
  # 256-point q15, q31 and f32 FFTs and the others), -O3, F3 SDK 9.21.00.36, TI Arm Clang 5.1.1.LTS. This only builds. Written 2026-12-20; README.md says which of its images ran on a board that day.
  # Output: $FFT_OUT/<board>/fft/ (image.hex, image.out, image.map, build-id.txt, ccfg.txt).
  OUT="$OUTROOT/$BOARD"; mkdir -p "$OUT"
  CC_BENCH_OUT="$OUT/ccbench" "$REPO/portability/boards/build_cc_bench.sh" "$BOARD" fft fft-O3 > "$OUT/build.log" 2>&1
  S="$OUT/ccbench/$BOARD/out/fft-O3"
  if [ -f "$S/image.hex" ] && [ -f "$S/ccfg.txt" ]; then
    rm -rf "$OUT/fft"; cp -R "$S" "$OUT/fft"
    echo "$BOARD fft: $(awk -F, '$2=="fft" && $3=="O3" {printf "flash %s B, RAM %s B", $5, $6}' "$OUT/ccbench/$BOARD/out/images.csv"), sha256 $(shasum -a 256 "$OUT/fft/image.hex" | cut -c1-16)"
    exit 0
  fi
  echo "BUILD FAILED: $BOARD (see $OUT/build.log)"; exit 1
fi
if [ "$BOARD" = f2800137 ]; then
  # LAUNCHXL-F2800137, TI C2000 compiler, no SysConfig (TI's device.c sets the 120 MHz clock). TI's FPU DSP library, CFFT_f32.
  C2K="$(python3 "$REPO/tools/frl/toolpath.py" c2000ware --path)" || exit 2
  CGT="$(python3 "$REPO/tools/frl/toolpath.py" c2000_cgt --path)" || exit 2
  rc=0
  for V in ${*:-ram flash}; do
    case "$V" in ram) MODE=RAM; DEF=""; LNK="$HERE/c2000/dsp_ram.cmd";; flash) MODE=FLASH; DEF="--define=_FLASH"; LNK="$HERE/c2000/dsp_flash.cmd";; *) echo "variant ram or flash"; exit 2;; esac
    B="$OUTROOT/$BOARD/$V"; rm -rf "$B"; mkdir -p "$B"
    ( cd "$B" || exit 1
      DSPI="$C2K/libraries/dsp/FPU/c28/include"; DSPL="$C2K/libraries/dsp/FPU/c28/lib/c28x_fpu_dsp_library_eabi.lib"
      CF="--opt_level=2 -v28 -ml -mt --float_support=fpu32 --abi=eabi --symdebug:dwarf --define=_LAUNCHXL_F2800137 --define=CPU1 $DEF \
 -I$HERE/c2000 -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib -I$CGT/include --diag_suppress=10063 -I$DSPI"
      echo "#define COMPILER_FLAGS \"--opt_level=2 -v28 -ml -mt --float_support=fpu32 -I$DSPI, $MODE\"" > flags.h
      for f in "$HERE/c2000/main.c" "$C2K/device_support/f280013x/common/source/device.c" "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"; do
        "$CGT/bin/cl2000" $CF --preinclude=flags.h -c "$f" --output_file="$(basename "${f%.*}").obj" 2>&1 | grep -E "error|fatal" && exit 1
      done
      "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=0x300 --heap_size=0 -i"$CGT/lib" --reread_libs --rom_model \
        -m fft.map -o fft.out *.obj "$LNK" "-l$DSPL" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a > link.log 2>&1 || { tail -20 link.log; exit 1; }
      "$CGT/bin/hex2000" --memwidth=16 --romwidth=16 --ti_txt -o fft.txt fft.out > /dev/null 2>&1
      echo "$BOARD $V: flash $(used fft.map 'FLASH[A-Z0-9_]*') words, RAM $(used fft.map 'RAM[A-Z0-9_]*') words (16-bit words, 2 bytes each), sha256 $(sha fft.txt)" ) || { echo "BUILD FAILED: $BOARD $V"; rc=1; }
  done
  exit $rc
fi

if [ "$BOARD" = mspm33c321a ]; then
  # TI's sysctl_mclk_syspll example gives the 160 MHz clock (its SysConfig file is used unedited); our test and harness replace its program.
  TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"        # SDK = MSPM33 SDK, CC = TI Arm Clang
  SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
  B="$OUTROOT/$BOARD/tb"; G="$B/gen"; rm -rf "$B"; mkdir -p "$G"
  EXD="$SDK/examples/nortos/LP_MSPM33C321A/driverlib/sysctl_mclk_syspll"
  cp "$EXD/sysctl_mclk_syspll.syscfg" "$G/" || { echo "no sysctl_mclk_syspll example in the SDK"; exit 2; }
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/sysctl_mclk_syspll.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SysConfig failed: $G/sysconfig.log"; exit 1; }
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --listGeneratedFiles --listReferencedFiles --output "$G" "$G/sysctl_mclk_syspll.syscfg" > "$G/files.txt" 2>> "$G/sysconfig.log"
  sed "s/--stack_size=256/--stack_size=4096/" "$EXD/ticlang/device_linker.cmd" > "$G/device_linker.cmd"
  GENC="$(grep '\.c$' "$G/files.txt" | sed "s|^\([^/]\)|$G/\1|")"
  P="$SDK/source/third_party/CMSIS"; ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
  grep -h "define CPUCLK_FREQ" "$G/ti_msp_dl_config.h"
  ( cd "$B" || exit 1
    CF="-O3 $ARCH @$G/device.opt -I$G -I$HERE -I$P/Core/Include -I$P/DSP/Include -I$SDK/source -gdwarf-3 -Wall -DARM_MATH_CM33 -DCPU_HZ=160000000u -DTB_OPT=\\\"-O3\\\" -DTB_BUILD_ID=\\\"fft-O3---160mhz\\\""
    # object names main.o and tb.o: the linker takes ./*.o in name order, which sets the addresses, so these names keep the image bytes the same as the lab's earlier build
    eval "\"$CC/bin/tiarmclang\" $CF -c \"$HERE/tb_fft.c\" -o main.o" && eval "\"$CC/bin/tiarmclang\" $CF -c \"$HERE/tb_m33.c\" -o tb.o" || exit 1
    for f in $GENC; do eval "\"$CC/bin/tiarmclang\" $CF -c \"$f\" -o \"$(basename "${f%.c}").o\"" || exit 1; done
    "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$P/DSP/lib/ticlang/m33/arm_cortexM33_math.a" "$G/device_linker.cmd" \
      -Wl,-m,fft.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o fft.out > link.log 2>&1 &&
    "$CC/bin/tiarmobjcopy" -O binary fft.out fft.bin &&
    echo "$BOARD tb: flash $(used fft.map 'FLASH') B, RAM $(used fft.map 'SRAM[A-Z0-9_]*') B, sha256 $(sha fft.bin)" ) || { echo "BUILD FAILED: $BOARD (see $B/link.log)"; exit 1; }
  exit 0
fi

ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
case "$BOARD" in
mspm0g3519) CHIP=g3519; START=startup_mspm0g351x_ticlang.c; STACKFROM=256; STACK=2048; SYSCFGFILE="$HERE/boards/fft_g3519.syscfg"; LP=;;
mspm0g5187) CHIP=g5187; START=startup_mspm0g518x_ticlang.c; STACKFROM=256; STACK=2048; SYSCFGFILE="$HERE/boards/fft_g5187.syscfg"; LP=;;
mspm0l1306) CHIP=l1306; START=startup_mspm0l130x_ticlang.c; STACKFROM=256; STACK=1024; SYSCFGFILE=; LP=LP_MSPM0L1306;;
*) echo "unknown board $BOARD"; exit 2;;
esac
. "$REPO/tools/frl/toolpaths.sh"                      # sets SDK (MSPM0 SDK) and CC (TI Arm Clang)
SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig)" || exit 2
G="$OUTROOT/$BOARD/gen"; rm -rf "$G"; mkdir -p "$G"
if [ -n "$SYSCFGFILE" ]; then cp "$SYSCFGFILE" "$G/fft.syscfg"; else   # L1306: TI's gpio_toggle_output example, unedited, 32 MHz
  cp "$SDK/examples/nortos/$LP/driverlib/gpio_toggle_output/gpio_toggle_output.syscfg" "$G/fft.syscfg" || exit 2; fi
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/fft.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SysConfig failed: $G/sysconfig.log"; exit 1; }
grep -h "define CPUCLK_FREQ" "$G/ti_msp_dl_config.h"
sed "s/--stack_size=$STACKFROM/--stack_size=$STACK/" "$G/device_linker.cmd" > "$G/device_linker_stack.cmd"
rc=0
for V in ${*:-main f32}; do
  case "$V" in main) XF="";; f32) XF="-DONLY_F32";; *) echo "variant main or f32"; exit 2;; esac
  B="$OUTROOT/$BOARD/$V"; rm -rf "$B"; mkdir -p "$B"; ( cd "$B" || exit 1
    CF="-O3 $ARCH @$G/device.opt -DARM_MATH_CM0 $XF -I$HERE/mspm0 -I$HERE -I$G -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source/third_party/CMSIS/DSP/Include -I$SDK/source -gdwarf-3 -Wall"
    for f in "$HERE/mspm0/dsp_bench.c" "$HERE/mspm0/main.c"; do "$CC/bin/tiarmclang" $CF -c "$f" -o "$(basename "${f%.c}").o" || exit 1; done
    "$CC/bin/tiarmclang" $CF -c "$G/ti_msp_dl_config.c" -o ti_msp_dl_config.o &&
    "$CC/bin/tiarmclang" $CF -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$START" -o startup.o &&
    "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" \
      "-l$SDK/source/third_party/CMSIS/DSP/lib/ticlang/m0p/arm_cortexM0l_math.a" "$G/device_linker_stack.cmd" \
      -Wl,-m,fft.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o fft.out > link.log 2>&1 &&
    "$CC/bin/tiarmobjcopy" -O binary fft.out fft.bin &&
    echo "$BOARD $V: flash $(used fft.map 'FLASH') B, RAM $(used fft.map 'SRAM[A-Z0-9_]*') B, sha256 $(sha fft.bin)" ) || { echo "BUILD FAILED: $BOARD $V (see $B/link.log)"; rc=1; }
done
exit $rc
