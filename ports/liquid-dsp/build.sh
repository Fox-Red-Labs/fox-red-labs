#!/bin/bash
# Build the liquid-dsp image (third-party/liquid-dsp, v1.8.4) for the LP-AM13E230. BUILD ONLY: never touches a probe or a board.
#   ports/liquid-dsp/build.sh  -> $OUT/ld.out, ld.map, size.txt   (OUT default ./out-liquid-dsp)
# VARIANT (default empty = the graded image; OUT then defaults to ./out-liquid-dsp):
#   sp    the same image with two double libm references (log, log10) in liquid's object files renamed to float shims (board/sp_math.c); OUT ./out-liquid-dsp-sp
#   fast  sp plus -fassociative-math -fno-signed-zeros -fno-trapping-math -ffinite-math-only on liquid's own files (reassociated sums, no NaN fallback in complex multiply); OUT ./out-liquid-dsp-fast
#   diag  trace image: soft-double routine and double libm references renamed to counting wrappers (board/diag_wrap.c), console of board/diag_main.c; OUT ./out-liquid-dsp-diag
#   The rename is tiarmobjcopy --redefine-sym on the compiled object files in $OUT/o; no source file under third-party/ changes.
# Env: EXTRA (extra compiler flags for main.c; -DLD_LIBM_TIMING adds the libm timing command), OPT (default -O2), HEAP (bytes of heap in the 96 kB data RAM, default 32768), STACK (bytes, default 24576; the stack sits in the 32 kB code-bus RAM).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; L="$REPO/third-party/liquid-dsp"
OPT="${OPT:--O2}"; HEAP="${HEAP:-32768}"; STACK="${STACK:-24576}"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds each tool the way frl does; FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG override
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
VARIANT="${VARIANT:-}"; case "$VARIANT" in ""|sp|fast|diag) ;; *) echo "VARIANT must be empty, sp, fast or diag"; exit 2;; esac
OUT="${OUT:-$PWD/out-liquid-dsp${VARIANT:+-$VARIANT}}"; G="$OUT/gen"; O="$OUT/o"
rm -rf "$O" "$G"; mkdir -p "$O" "$G"
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/ld.syscfg" > "$OUT/sysconfig.log" 2>&1 || { echo "SysConfig failed: $OUT/sysconfig.log"; tail -5 "$OUT/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp"
# the library: same flags as the Mac reference (no fused multiply-add, no SIMD, error text off)
if [ "$VARIANT" = fast ]; then FASTF="-fassociative-math -fno-signed-zeros -fno-trapping-math -ffinite-math-only"; else FASTF=""; fi
LDEF="-I$HERE/board/shim -ffp-contract=off -DLIQUID_SUPPRESS_ERROR_OUTPUT=1 -I$L/include -I$HERE/board"
CF="$OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections"
cd "$OUT"; : > build.log; ok=1
cc1() { echo "$CC/bin/tiarmclang $*" >> build.log; "$CC/bin/tiarmclang" "$@" >> build.log 2>&1 || ok=0; }
for s in $(cat "$HERE/sources.txt"); do cc1 $CF $FASTF $LDEF -c "$L/$s" -o "$O/$(echo "$s" | tr '/' '_').o"; done
cc1 $CF $LDEF -c "$HERE/board/ld_test.c" -o "$O/ld_test.o"
cc1 $CF -c "$HERE/board/shim.c" -o "$O/shim.o"
MAINC="$HERE/board/main.c"; MAININC=""
if [ "$VARIANT" = diag ]; then MAINC="$HERE/board/diag_main.c"; MAININC="-I$L/include"; fi
cc1 $CF $INC -I$HERE/board $MAININC ${EXTRA:-} -DSTACKB=$STACK -DHEAPB=$HEAP -c "$MAINC" -o "$O/main.o"
if [ "$VARIANT" = sp ] || [ "$VARIANT" = fast ]; then
  RN="--redefine-sym log=__sp_log --redefine-sym log10=__sp_log10"
  cc1 $CF -c "$HERE/board/sp_math.c" -o "$O/sp_math.o"
elif [ "$VARIANT" = diag ]; then
  RN=""; for r in dadd dsub dmul ddiv f2d d2f ui2d i2d d2iz d2uiz dcmpeq dcmplt dcmple dcmpge dcmpgt dcmpun; do RN="$RN --redefine-sym __aeabi_$r=__wrap___aeabi_$r"; done
  for r in log log10 sqrt sin cos; do RN="$RN --redefine-sym $r=__wrap_$r"; done
  cc1 $CF -c "$HERE/board/diag_wrap.c" -o "$O/diag_wrap.o"
fi
if [ -n "${RN:-}" ]; then   # rename undefined references in the library's own objects (not in libc.a, not in the wrappers)
  for f in "$O"/src_*.o "$O"/ld_test.o; do "$CC/bin/tiarmobjcopy" $RN "$f" || ok=0; done
fi
for f in "$G"/*.c; do cc1 $CF $INC -c "$f" -o "$O/$(basename "${f%.c}").o"; done
sed -E "s/^--stack_size=.*/--stack_size=$STACK/; s/^--heap_size=.*/--heap_size=$HEAP/; s#^( *\\.stack +): > RAM_S#\\1: > RAM_C#" \
  "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > linker.cmd
if [ "$VARIANT" = diag ]; then awk '{print} /^ *\.stack +: > RAM_C/{print "    .dataC        : type = NOLOAD, > RAM_C"}' linker.cmd > linker.cmd.new && mv linker.cmd.new linker.cmd; fi
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
if [ $ok = 1 ]; then
  "$CC/bin/tiarmclang" $ARCH "$O"/*.o $LIBS ./linker.cmd -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
    -Wl,--unused_section_elimination=on -Wl,-m,ld.map "-L$CC/lib" -llibc.a -o ld.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' ld.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
FL=$(grep -E '^ +FLASH_BANK0 ' ld.map | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' ld.map | awk '{print $4}'); RC=$(grep -E '^ +RAM_C ' ld.map | awk '{print $4}')
echo "am13e230 liquid-dsp v1.8.4${VARIANT:+ variant=$VARIANT} opt=$OPT flash_used=$((16#$FL)) ram_s_used=$((16#$RS)) ram_c_used=$((16#$RC)) heap_bytes=$HEAP stack_bytes=$STACK" | tee size.txt
echo "built $OUT/ld.out"
