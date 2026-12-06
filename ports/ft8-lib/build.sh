#!/bin/bash
# Build the FT8 image (third-party/ft8_lib, MIT) for the LP-AM13E230. BUILD ONLY: never touches a probe or a board.
#   ports/ft8-lib/build.sh  -> $OUT/ft8.out, ft8.map, size.txt   (OUT default ./out-ft8)
# Env: OPT (default -Os), HEAP (bytes of heap in the 96 kB data RAM, default 90112), STACK (bytes, default 16384; stack, data and bss sit in the 32 kB code-bus RAM),
#      RATE FMIN FMAX TOSR FOSR (the reduced configuration; defaults 4000 800 1850 2 2).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; L="$REPO/third-party/ft8_lib"
OPT="${OPT:--Os}"; HEAP="${HEAP:-90112}"; STACK="${STACK:-16384}"
RATE="${RATE:-4000}"; FMIN="${FMIN:-800}"; FMAX="${FMAX:-1850}"; TOSR="${TOSR:-2}"; FOSR="${FOSR:-2}"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }   # finds each tool the way frl does; FRL_AM13_SDK, FRL_TICLANG, FRL_SYSCONFIG override
SDK="$(tp am13_sdk --path)" || exit 2
CC="$(tp ticlang --path)" || exit 2
SYSCFG_PATH="${SYSCFG_PATH:-$(dirname "$(tp sysconfig --version 1.28.0)")}"; NODE="$SYSCFG_PATH/nodejs/node"
OUT="${OUT:-$PWD/out-ft8}"; G="$OUT/gen"; O="$OUT/o"
rm -rf "$O" "$G"; mkdir -p "$O" "$G"
"$NODE" "$SYSCFG_PATH/dist/cli.js" --product "$SDK/.metadata/product.json" --quiet --treatWarningsAsErrors \
  --output "$G" "$HERE/board/ft8.syscfg" > "$OUT/sysconfig.log" 2>&1 || { echo "SysConfig failed: $OUT/sysconfig.log"; tail -5 "$OUT/sysconfig.log"; exit 1; }
ARCH="-mcpu=cortex-m33 -march=armv8.1-m.main+cdecp0 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
INC="-I$SDK/source/compiler/m33_ti_arm_clang -I$SDK/source/device/am13e230x/include -I$SDK/source/device/am13e230x/include/hw \
 -I$SDK/ti_sdk_config/am13e230x/default/device_support/include -I$SDK/source/arch/include -I$SDK/source/arch/m33/include \
 -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg -I$SDK/ti_sdk_config/am13e230x/default/arch_cfg/m33 -I$SDK/source/cmsis/Core/Include \
 -I$SDK/source/driverlib/am13e230x -I$SDK/source/utils/log/include -I$SDK/ti_sdk_config/am13e230x/default/utils_cfg -I$SDK/source \
 -I$G -I$SDK/examples/empty/am13e230x_lp -I$L -I$HERE/board"
DEF="-DHAVE_STPCPY -DFT8R_RATE=$RATE -DFT8R_FMIN=$FMIN -DFT8R_FMAX=$FMAX -DFT8R_TOSR=$TOSR -DFT8R_FOSR=$FOSR"
cd "$OUT"; : > build.log; ok=1
cc1() { echo "$CC/bin/tiarmclang $*" >> build.log; "$CC/bin/tiarmclang" "$@" >> build.log 2>&1 || ok=0; }
for f in "$L"/ft8/{constants,crc,decode,encode,ldpc,message,text}.c "$L"/common/monitor.c "$L"/fft/kiss_fft.c "$L"/fft/kiss_fftr.c "$HERE"/board/*.c "$G"/*.c; do
  cc1 $OPT $ARCH -g -w -std=gnu11 -ffunction-sections -fdata-sections $INC $DEF "-DLOG_PRINTF(...)=((void)0)" -c "$f" -o "$O/$(basename "${f%.c}").o"
done
sed -E "s/^--stack_size=.*/--stack_size=$STACK/; s/^--heap_size=.*/--heap_size=$HEAP/; s#^( *\\.(data|bss|stack|vtable) +): > RAM_S#\\1: > RAM_C#" \
  "$SDK/ti_sdk_config/am13e230x/default/linker_m33_ti_arm_clang.cmd" > linker.cmd
LIBS="-Wl,-i$SDK/build/am13e230x/lib/Release -llibti_sdk_cfg_default_m33_ti_arm_clang.a -llibarch_ti_sdk_cfg_default_m33_ti_arm_clang.a \
 -llibdriverlib_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibutils_nortos_ti_sdk_cfg_default_m33_ti_arm_clang.a -llibam13e230x_m33_ti_arm_clang.a"
if [ $ok = 1 ]; then
  "$CC/bin/tiarmclang" $ARCH "$O"/*.o $LIBS ./linker.cmd -Wl,--rom_model -Wl,--reread_libs -Wl,--diag_suppress=10063 \
    -Wl,--unused_section_elimination=on -Wl,-m,ft8.map "-L$CC/lib" -llibc.a -o ft8.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' ft8.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
FL=$(grep -E '^ +FLASH_BANK0 ' ft8.map | awk '{print $4}'); RS=$(grep -E '^ +RAM_S ' ft8.map | awk '{print $4}'); RC=$(grep -E '^ +RAM_C ' ft8.map | awk '{print $4}')
echo "am13e230 ft8 opt=$OPT rate=$RATE band=$FMIN-$FMAX osr=${TOSR}x${FOSR} flash_used=$((16#$FL)) ram_s_used=$((16#$RS)) ram_c_used=$((16#$RC)) heap_bytes=$HEAP stack_bytes=$STACK" | tee size.txt
echo "built $OUT/ft8.out"
