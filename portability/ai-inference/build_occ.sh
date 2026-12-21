#!/bin/bash
# Build the room-occupancy timing program for one board. BUILD ONLY: never touches a probe or a board.
#   ./build_occ.sh <board> [model ...]
#   board: mspm0g3507 | mspm0g3519 | mspm0g5187 | mspm0l1306 | mspm0l2228 | mspm33c321a | cc2755p10 | cc2340r5 | cc35x1   (the other boards: see README.md)
#          cc2755p10, cc2340r5, cc35x1 take levels (O3, Os) instead of models; see the case below
#   model: occ_cnn_500 (default) | occ_cnn_2k | occ_cnn_8k | occ_cnn_30k. Not on the MSPM0G3507: its one image holds all four.
# What it builds, the way the stored rows were built:
#   MSPM0: each model's C source is compiled at -O3 by TI Arm Clang 4.0.4 (the compiler that made the stored model archives) with the
#          archive's own options and put into an archive with tiarmar; the harness, SysConfig output and start-up file are compiled at
#          -O2 by TI Arm Clang 5.1.1 and linked with the archive. The G3507 image holds the four models; the others hold one.
#   MSPM33C321A: the model source and the harness both at -O3 by TI Arm Clang 5.1.1, one model per image, 160 MHz.
# SysConfig makes the clock and peripheral files from the SDK's own example file for the board; nothing is edited by hand.
# Tools are found the way frl finds them (TI's install folders, or FRL_MSPM0_SDK, FRL_MSPM33_SDK, FRL_SYSCONFIG, FRL_TICLANG).
# Output: $OCC_OUT/<board>/<model>/ (default OCC_OUT is ./out/occ). Each build prints the flash and RAM it uses, in bytes, and the first
# 16 hex digits of the SHA-256 of the image bytes (occupancy.bin, the loaded bytes without debug information).
# OCC_COMPARE=<an earlier occupancy.out or .bin> also compares the image bytes with it and says equal or different.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
BOARD="${1:?board: mspm0g3507 mspm0g3519 mspm0g5187 mspm0l1306 mspm0l2228 mspm33c321a cc2755p10 cc2340r5 cc35x1 am13e230}"; shift
# LP-AM13E230 (written 2026-12-20; this only builds): ./build_occ.sh am13e230 [model ...] -> $AM13_OUT/occ-<model>-<O3|Os>/occupancy.out (default ./out/am13e230).
# Plain C only, -O3 and -Os, 200 MHz, AM13E2x SDK 26.01.00.03, TI Arm Clang 5.1.1.LTS; harness am13e230/bench/occupancy/main.c. The NPU and NNC
# images are not built: TI's NNC compiler is not shipped.
if [ "$BOARD" = am13e230 ]; then exec "$HERE/../am13-run/build_am13.sh" occ "$@"; fi
MODELS="${*:-occ_cnn_500}"
OUTROOT="${OCC_OUT:-$PWD/out/occ}"
case "$BOARD" in
cc2755p10|cc2340r5)
  # LP-EM-CC2755P10 (Cortex-M33F, 96 MHz) and LP-EM-CC2340R5 (Cortex-M0+, 48 MHz): the four models in ONE image, plain C, model code at
  # -O3 (the rows; -Os is also built), harness -O2, F3 SDK 9.21.00.36, TI Arm Clang 5.1.1.LTS for the harness. This only builds. Written 2026-12-20; README.md says which of its images ran on a board that day.
  # The arguments are levels, not models: ./build_occ.sh cc2755p10 [O3 Os]   (default O3).
  # The CC2340R5 links model archives built here from the model C source with TI Arm Clang 4.0.4.LTS (the way the MSPM0 boards' are).
  # Output: $OCC_OUT/<board>/c-<level>/ (image.hex, image.out, image.map, build-id.txt, ccfg.txt); run it with run_occ.py.
  rc=0; mkdir -p "$OUTROOT/$BOARD"
  for O in ${*:-O3}; do
    CC_BENCH_OUT="$OUTROOT/$BOARD/ccbench" "$REPO/portability/boards/build_cc_bench.sh" "$BOARD" ai_occ "ai_occ_c-$O" > "$OUTROOT/$BOARD/build-$O.log" 2>&1
    S="$OUTROOT/$BOARD/ccbench/$BOARD/out/ai_occ_c-$O"
    if [ -f "$S/image.hex" ] && [ -f "$S/ccfg.txt" ]; then
      rm -rf "$OUTROOT/$BOARD/c-$O"; cp -R "$S" "$OUTROOT/$BOARD/c-$O"
      echo "$BOARD all four models -$O: $(awk -F, -v o="$O" '$2=="ai_occ_c" && $3==o {printf "flash %s B, RAM %s B", $5, $6}' "$OUTROOT/$BOARD/ccbench/$BOARD/out/images.csv"), sha256 $(shasum -a 256 "$OUTROOT/$BOARD/c-$O/image.hex" | cut -c1-16)"
    else echo "BUILD FAILED: $BOARD -$O (see $OUTROOT/$BOARD/build-$O.log)"; rc=1; fi
  done
  exit $rc;;
cc35x1)
  # LP-EM-CC35X1 (Cortex-M33, 160 MHz): the four models in one FreeRTOS image, harness and model code at the same level, Wi-Fi SDK
  # 10.20.00.39, TI Arm Clang 5.1.1.LTS. A copy of TI's drivers/uart2echo example: the image does not start the radio or join a network.
  # Written 2026-12-20; the O3 image RAN on the board that day (one run), the Os image was not run. Levels: Os O3 (default both). Output: $OCC_OUT/cc35x1/occ/<level>/freertos/ticlang/
  # (uart2echo.out and toolbox/tool_settings.json for run_occ.py cc35x1).
  CC35_OUT="$OUTROOT/cc35x1" exec bash "$REPO/cc35x1/occ/build.sh" ${*:-Os O3};;
esac
MODELS="${*:-occ_cnn_500}"
M="$HERE/models"
hex() { echo $((16#$1)); }
used() { grep -E "^ +($2) +[0-9a-f]{8} " "$1" | awk '{print $4}' | while read -r h; do hex "$h"; done | awk '{s+=$1} END{printf "%d", s}'; }
sha() { shasum -a 256 "$1" | cut -c1-16; }
for m in $MODELS; do [ -d "$M/$m" ] || { echo "unknown model $m (occ_cnn_500 occ_cnn_2k occ_cnn_8k occ_cnn_30k)"; exit 2; }; done

compare() { # compare <new .bin> <ObjCopy dir>: bytes against $OCC_COMPARE
  [ -n "${OCC_COMPARE:-}" ] || return 0
  local ref="$OCC_COMPARE"
  case "$ref" in *.bin) ;; *) "$2/bin/tiarmobjcopy" -O binary "$ref" "$1.ref.bin" && ref="$1.ref.bin";; esac
  if cmp -s "$1" "$ref"; then echo "   compared with $OCC_COMPARE: equal ($(wc -c < "$1" | tr -d ' ') bytes)"
  else echo "   compared with $OCC_COMPARE: DIFFERENT (new $(wc -c < "$1" | tr -d ' ') bytes, earlier $(wc -c < "$ref" | tr -d ' ') bytes, $(cmp -l "$1" "$ref" 2>/dev/null | wc -l | tr -d ' ') bytes differ)"; fi; }

if [ "$BOARD" = mspm33c321a ]; then
  TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"        # SDK = MSPM33 SDK, CC = TI Arm Clang
  SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
  G="$OUTROOT/$BOARD/gen"; rm -rf "$G"; mkdir -p "$G"
  EXD="$SDK/examples/nortos/LP_MSPM33C321A/driverlib/sysctl_mclk_syspll"
  cp "$EXD/sysctl_mclk_syspll.syscfg" "$G/" || { echo "no sysctl_mclk_syspll example in the SDK"; exit 2; }
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/sysctl_mclk_syspll.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SysConfig failed: $G/sysconfig.log"; exit 1; }
  "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --listGeneratedFiles --listReferencedFiles --output "$G" "$G/sysctl_mclk_syspll.syscfg" > "$G/files.txt" 2>> "$G/sysconfig.log"
  sed "s/--stack_size=256/--stack_size=8192/" "$EXD/ticlang/device_linker.cmd" > "$G/device_linker.cmd"
  GENC="$(grep '\.c$' "$G/files.txt" | sed "s|^\([^/]\)|$G/\1|")"
  ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
  grep -h "define CPUCLK_FREQ" "$G/ti_msp_dl_config.h"
  rc=0
  for m in $MODELS; do
    B="$OUTROOT/$BOARD/$m"; rm -rf "$B"; mkdir -p "$B"
    ( cd "$B" || exit 1
      CF="-O3 $ARCH @$G/device.opt -I$G -I$HERE/m33 -I$HERE/../coremark/mspm33c321a -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall -DCPU_HZ=160000000u -I$M/$m -DM=$m -DBOARD_HEADER=\\\"ti_msp_dl_config.h\\\""
      eval "\"$CC/bin/tiarmclang\" $CF -c \"$HERE/m33/occ_m33.c\" -o main.o" && eval "\"$CC/bin/tiarmclang\" $CF -c \"$M/$m/$m.c\" -o $m.o" || exit 1
      for f in $GENC; do eval "\"$CC/bin/tiarmclang\" $CF -c \"$f\" -o \"$(basename "${f%.c}").o\"" || exit 1; done
      "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 ./*.o -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker.cmd" \
        -Wl,-m,occupancy.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o occupancy.out > link.log 2>&1 &&
      "$CC/bin/tiarmobjcopy" -O binary occupancy.out occupancy.bin &&
      echo "$BOARD $m: flash $(used occupancy.map 'FLASH') B, RAM $(used occupancy.map 'SRAM[A-Z0-9_]*') B, sha256 $(sha occupancy.bin)" && compare "$B/occupancy.bin" "$CC" ) || { echo "BUILD FAILED: $BOARD $m (see $B/link.log)"; rc=1; }
  done
  exit $rc
fi

ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
case "$BOARD" in
mspm0g3507) LP=LP_MSPM0G3507; START=startup_mspm0g350x_ticlang.c; EXAMPLE=sysctl_mclk_syspll; STACK=4096; ALL=1;;
mspm0g3519) LP=LP_MSPM0G3519; START=startup_mspm0g351x_ticlang.c; EXAMPLE=sysctl_mclk_syspll; STACK=2048; ALL=0;;
mspm0g5187) LP=LP_MSPM0G5187; START=startup_mspm0g518x_ticlang.c; EXAMPLE=sysctl_mclk_syspll; STACK=2048; ALL=0;;
mspm0l1306) LP=LP_MSPM0L1306; START=startup_mspm0l130x_ticlang.c; EXAMPLE=gpio_toggle_output; STACK=1024; ALL=0;;
mspm0l2228) LP=LP_MSPM0L2228; START=startup_mspm0l222x_ticlang.c; EXAMPLE=gpio_toggle_output; STACK=2048; ALL=0;;
*) echo "unknown board $BOARD"; exit 2;;
esac
[ $ALL = 1 ] && MODELS="occ_cnn_500 occ_cnn_2k occ_cnn_8k occ_cnn_30k"
. "$REPO/tools/frl/toolpaths.sh"                      # sets SDK (MSPM0 SDK) and CC (TI Arm Clang, 5.1.1 where installed)
CC4="$(python3 "$REPO/tools/frl/toolpath.py" ticlang --version 4.0.4.LTS --path)" || exit 2
SYSCFG="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig)" || exit 2
echo "harness compiler: $("$CC/bin/tiarmclang" --version | head -1 | sed 's/^TI Arm Clang Compiler //'); model compiler: $("$CC4/bin/tiarmclang" --version | head -1 | sed 's/^TI Arm Clang Compiler //')"
case "$("$CC4/bin/tiarmclang" --version | head -1)" in *4.0.4*) ;; *) echo "NOTE: TI Arm Clang 4.0.4.LTS is not installed; the model is built with the compiler above, so the image bytes may differ from the stored rows' images.";; esac
G="$OUTROOT/$BOARD/gen"; rm -rf "$G"; mkdir -p "$G"
cp "$SDK/examples/nortos/$LP/driverlib/$EXAMPLE/$EXAMPLE.syscfg" "$G/" || { echo "no $EXAMPLE example for $LP in the SDK"; exit 2; }
"$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/$EXAMPLE.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SysConfig failed: $G/sysconfig.log"; exit 1; }
grep -h "define CPUCLK_FREQ" "$G/ti_msp_dl_config.h"
sed -E "s/--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > "$G/device_linker_stack.cmd"
OPT4="-mcpu=cortex-m0plus -march=thumbv6m -mtune=cortex-m0plus -mthumb -mfloat-abi=soft -Wno-return-type -ffp-contract=off -ffunction-sections -fdata-sections"
B="$OUTROOT/$BOARD/$(echo $MODELS | tr ' ' '+')"; [ $ALL = 1 ] && B="$OUTROOT/$BOARD/all"; rm -rf "$B"; mkdir -p "$B"
rc=0
( cd "$B" || exit 1
  INC=""; LIBS=""
  for m in $MODELS; do
    "$CC4/bin/tiarmclang" $OPT4 -O3 -I"$M/$m" -c "$M/$m/$m.c" -o "$m.O3.o" || exit 1
    "$CC4/bin/tiarmar" rcs "model_$m.a" "$m.O3.o" || exit 1
    INC="$INC -I$M/$m"; LIBS="$LIBS $B/model_$m.a"
  done
  # The harness defines the model through -DM for one model, and names the four models itself for the G3507 image.
  if [ $ALL = 1 ]; then H="$HERE/mspm0/occ_all.c"; DEF="-I$M"; else H="$HERE/mspm0/occ_one.c"; DEF="-DM=$MODELS"; fi
  CF="-O2 $ARCH @$G/device.opt -I$G -I$HERE/../irq-latency $INC $DEF -I$SDK/source/third_party/CMSIS/Core/Include -I$SDK/source -gdwarf-3 -Wall"
  "$CC/bin/tiarmclang" $CF -c "$H" -o main.o &&
  CFGO=cfg.o; OBJS="main.o cfg.o startup.o"
  if [ $ALL = 1 ]; then CFGO=ti_msp_dl_config.o; OBJS="main.o startup.o ti_msp_dl_config.o"; fi   # the G3507 image was linked as ./*.o, in name order
  "$CC/bin/tiarmclang" $CF -c "$G/ti_msp_dl_config.c" -o $CFGO &&
  "$CC/bin/tiarmclang" $CF -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/$START" -o startup.o &&
  "$CC/bin/tiarmclang" $ARCH -Wl,-u,_c_int00 $OBJS $LIBS -l"$G/device.cmd.genlibs" "-L$SDK/source" "$G/device_linker_stack.cmd" \
    -Wl,-m,occupancy.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o occupancy.out > link.log 2>&1 &&
  "$CC/bin/tiarmobjcopy" -O binary occupancy.out occupancy.bin &&
  echo "$BOARD $MODELS: flash $(used occupancy.map 'FLASH') B, RAM $(used occupancy.map 'SRAM[A-Z0-9_]*') B, sha256 $(sha occupancy.bin)" && compare "$B/occupancy.bin" "$CC" ) || { echo "BUILD FAILED: $BOARD (see $B/link.log)"; rc=1; }
exit $rc
