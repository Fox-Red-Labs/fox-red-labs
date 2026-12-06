#!/bin/bash
# Build the Speex image (third-party/speex, Speex-1.2.1) for the LP-AM13E230. BUILD ONLY: never touches a probe or a board.
#   ports/speex/build.sh  -> $OUT/speex.out, speex.map, size.txt   (OUT default ./out-speex)
# Env: MODE (fixed | float, default fixed), OPT (default -O2), HEAP (bytes, default 65536; in the 96 kB data RAM), STACK (bytes, default 24576; stack, data and bss sit in the 32 kB code-bus RAM).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; L="$REPO/third-party/speex"
MODE="${MODE:-fixed}"; OPT="${OPT:--O2}"; HEAP="${HEAP:-65536}"; STACK="${STACK:-24576}"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds each tool the way frl does; FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG override
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
OUT="${OUT:-$PWD/out-speex-$MODE}"; G="$OUT/gen"; O="$OUT/o"
rm -rf "$O" "$G"; mkdir -p "$O" "$G"
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/speex.syscfg" > "$OUT/sysconfig.log" 2>&1 || { echo "SysConfig failed: $OUT/sysconfig.log"; tail -5 "$OUT/sysconfig.log"; exit 1; }
if [ "$MODE" = fixed ]; then SD="-DFIXED_POINT -DDISABLE_FLOAT_API -DUSE_KISS_FFT"; FFT="kiss_fft kiss_fftr"
else SD="-DFLOATING_POINT -DUSE_SMALLFT"; FFT="smallft"; fi
SRC="bits cb_search exc_10_16_table exc_10_32_table exc_20_32_table exc_5_256_table exc_5_64_table exc_8_128_table fftwrap filters gain_table gain_table_lbr hexc_10_32_table hexc_table high_lsp_tables lpc lsp lsp_tables_nb ltp modes modes_wb nb_celp quant_lsp sb_celp speex speex_callbacks speex_header stereo vbr vq window $FFT"
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp -I$L/include -I$L/libspeex -I$HERE/config -I$HERE/config/speex -I$HERE/board"
SPXD="$SD -DEXPORT= -DVAR_ARRAYS -include $HERE/board/spx_alloc.h"
cd "$OUT"; : > build.log; ok=1
cc1() { echo "$CC/bin/tiarmclang $*" >> build.log; "$CC/bin/tiarmclang" "$@" >> build.log 2>&1 || ok=0; }
for s in $SRC; do cc1 $OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections $INC $SPXD -c "$L/libspeex/$s.c" -o "$O/$s.o"; done
cc1 $OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections $INC $SPXD -c "$HERE/board/speex_run.c" -o "$O/speex_run.o"
cc1 $OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections $INC $SD -DSTACKB=$STACK -c "$HERE/board/main.c" -o "$O/main.o"
for f in "$G"/*.c; do cc1 $OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections $INC -c "$f" -o "$O/$(basename "${f%.c}").o"; done
sed -E "s/^--stack_size=.*/--stack_size=$STACK/; s/^--heap_size=.*/--heap_size=$HEAP/; s#^( *\\.(data|bss|stack|vtable) +): > RAM_S#\\1: > RAM_C#" \
  "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > linker.cmd
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
if [ $ok = 1 ]; then
  "$CC/bin/tiarmclang" $ARCH "$O"/*.o $LIBS ./linker.cmd -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
    -Wl,--unused_section_elimination=on -Wl,-m,speex.map "-L$CC/lib" -llibc.a -o speex.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' speex.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
FL=$(grep -E '^ +FLASH_BANK0 ' speex.map | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' speex.map | awk '{print $4}'); RC=$(grep -E '^ +RAM_C ' speex.map | awk '{print $4}')
echo "am13e230 speex mode=$MODE opt=$OPT flash_used=$((16#$FL)) ram_s_used=$((16#$RS)) ram_c_used=$((16#$RC)) heap_bytes=$HEAP stack_bytes=$STACK" | tee size.txt
echo "built $OUT/speex.out"
