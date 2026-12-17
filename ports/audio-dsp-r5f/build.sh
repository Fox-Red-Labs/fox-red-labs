#!/bin/bash
# Build one RAM image of the R5F audio benchmarks for the LP-AM243 (R5F core 0). BUILD ONLY: never touches a probe or a board.
#   build.sh <image> [opt]       images (nine): dsp-ram dsp-tcm mix speex-float speex-fixed ebur opus-float opus-fixed rnn-ram
#   output: build/<image>/<image>.out, .map, size.txt
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; U="$HERE/upstream"   # sources fetched by fetch.sh
IMG="$1"; OPT="${2:--O3}"
SDK=${SDK:-$HOME/ti/mcu_plus_sdk_am243x_12_01_00_33}; CG=${CG:-/Applications/ti/ti-cgt-armllvm_release}; SYSCFG=${SYSCFG:-/Applications/ti/sysconfig_1.27.0}
B="$HERE/build/$IMG"; G="$HERE/build/gen"; rm -rf "$B"; mkdir -p "$B/o"
if [ ! -f "$G/linker.cmd" ]; then   # TI's own CoreMark example configuration: 800 MHz, UART0 console
  mkdir -p "$G"
  "$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" \
    "$SDK/examples/benchmarks/coremark_benchmark/am243x-lp/r5fss0-0_nortos/example.syscfg" > "$G/sysconfig.log" 2>&1 || { echo SYSCONFIG FAILED; tail "$G/sysconfig.log"; exit 1; }
fi
PLACE=ram; case "$IMG" in *-tcm) PLACE=tcm;; esac
KIND="${IMG%%-*}"
# linker file: OCSRAM 1.3 MB for core 0, bigger stack and heap, bench buffers in MSRAM or BTCM, hot code in ATCM for the tcm build
python3 "$HERE/mklink.py" "$G/linker.cmd" "$B/linker.cmd" "$PLACE" "$KIND" || exit 1
CFA="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -g $OPT -ffunction-sections -fdata-sections -ffp-contract=off -w"
CF="$CFA ${ISA:--mthumb}"
DEF="-DSOC_AM243X -DOS_NORTOS -DPLACE=\"$PLACE\""
INC="-I$HERE/src -I$CG/include/c -I$SDK/source -I$SDK/source/kernel/dpl/ -I$G"
cd "$B"; : > build.log; ok=1; OBJS=""
cc1() { o="$1"; shift; OBJS="$OBJS o/$o.obj"; echo "tiarmclang $*" >> build.log; "$CG/bin/tiarmclang" -c $DEF $INC "$@" -o "o/$o.obj" >> build.log 2>&1 || { ok=0; echo "FAILED $o" >> build.log; }; }
for f in ti_drivers_config ti_drivers_open_close ti_board_config ti_board_open_close ti_dpl_config ti_pinmux_config ti_power_clock_config; do cc1 $f $CF "$G/$f.c"; done
cc1 board $CF "$HERE/src/board.c"
case "$KIND" in
  dsp|mix)
    D=$SDK/source/cmsis/DSP/Source; CI="-I$SDK/source/cmsis/DSP/Include -I$SDK/source/cmsis/Core/Include -DARM_MATH_CM4 -DARM_MATH_LOOPUNROLL -D__FPU_PRESENT=1 -DARM_MATH_ROUNDING"
    SRCF=bench_dsp.c; [ "$KIND" = mix ] && SRCF=bench_mix.c
    cc1 main $CF $CI "$HERE/src/$SRCF"
    for f in FilteringFunctions/arm_biquad_cascade_df2T_f32 FilteringFunctions/arm_biquad_cascade_df2T_init_f32 FilteringFunctions/arm_fir_f32 FilteringFunctions/arm_fir_init_f32 \
             TransformFunctions/arm_rfft_fast_f32 TransformFunctions/arm_rfft_fast_init_f32 TransformFunctions/arm_cfft_f32 TransformFunctions/arm_cfft_radix8_f32 \
             TransformFunctions/arm_bitreversal2_c TransformFunctions/arm_bitreversal CommonTables/arm_common_tables CommonTables/arm_const_structs; do
      [ -f "$D/$f.c" ] && cc1 $(basename $f) $CF $CI "$D/$f.c"; done;;
  *) VARIANT="${IMG#*-}"; . "$HERE/build_$KIND.sh" ;;
esac
if [ $ok = 1 ]; then
  LP="-Wl,-i$G -Wl,-i$SDK/source/kernel/nortos/lib -Wl,-i$SDK/source/drivers/lib -Wl,-i$SDK/source/board/lib -Wl,-i$CG/lib"
  LIBS="-lnortos.am243x.r5f.ti-arm-clang.release.lib -ldrivers.am243x.r5f.ti-arm-clang.nortos.release.lib -lboard.am243x.r5f.ti-arm-clang.nortos.release.lib -llibc.a -llibsysbm.a"
  "$CG/bin/tiarmclang" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--use_memset=fast -Wl,--use_memcpy=fast -Wl,--unused_section_elimination=on \
    $LP -Wl,-m="$B/$IMG.map" -o "$B/$IMG.out" $OBJS $LIBS "$B/linker.cmd" >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit|FAILED" build.log | head -20; exit 1; fi
{ echo "image $IMG place=$PLACE opt=$OPT"; "$CG/bin/tiarmsize" -A "$IMG.out" | grep -E "^\.(text|rodata|data|bss|sysmem|stack|bench|tcm)" ; } > size.txt
cat size.txt; echo "built $B/$IMG.out"
