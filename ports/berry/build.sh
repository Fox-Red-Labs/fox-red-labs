#!/bin/bash
# Build Berry 1.1.0 for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM) with TI Arm Clang and the MSPM0 SDK DriverLib, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/berry/build.sh        -> $OUT/berry.out, berry.map, build.log, size.txt        (OUT default ./out-berry)
#   ports/berry/build.sh mac    -> $OUT/berry-ref: Berry built from the same source for this Mac with its own Makefile (the reference for the test compare)
# Env: CFX (extra compiler flags, e.g. -DBE_MAX_PARSER_DEPTH=25), OPT (default -Os), HEAP (bytes of Berry heap, default 26624), STACK (bytes of C stack, default 5632), SYSCONFIG_DIR.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; BY="$REPO/third-party/berry"
OUT="${OUT:-$PWD/out-berry}"; mkdir -p "$OUT"
if [ "${1:-}" = mac ]; then
  rm -rf "$OUT/mac"; mkdir -p "$OUT/mac"; cp -R "$BY"/src "$BY"/default "$BY"/tools "$BY"/Makefile "$BY"/tests "$OUT/mac/"
  ( cd "$OUT/mac" && make -j8 > ../mac-build.log 2>&1 ) || { echo "MAC BUILD FAILED"; tail "$OUT/mac-build.log"; exit 1; }
  cp "$OUT/mac/berry" "$OUT/berry-ref"; echo "built $OUT/berry-ref (upstream source and default config, unmodified)"; exit 0
fi
OPT="${OPT:--Os}"; HEAP="${HEAP:-26624}"; STACK="${STACK:-5632}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2   # FRL_SYSCONFIG or SYSCONFIG_DIR overrides
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
B="$OUT"; G="$OUT/gen"; W="$OUT/work"; rm -rf "$B/o" "$W"; mkdir -p "$B/o" "$G" "$W"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/board/berry.syscfg" "$G/berry.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/board/berry.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/berry.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
# Berry's own pre-build step: coc (Python) turns the constant objects and strings of src/ and the board folder into headers in work/generate
cp -R "$BY/src" "$W/src"; cp -R "$HERE/board" "$W/board"; cp -R "$BY/tools" "$W/tools"
( cd "$W" && mkdir -p generate && python3 tools/coc/coc -o generate src board -c board/berry_conf.h > "$B/coc.log" 2>&1 ) || { echo "COC FAILED"; tail "$B/coc.log"; exit 1; }
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$W/board" -I"$W/src" -I"$W/generate" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -std=gnu11 -ffunction-sections -fdata-sections -DFRL_HEAP_BYTES="$HEAP" -DZB_STACK_BYTES="$STACK" ${CFX:-})
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c" -o o/startup.o
for f in "$W"/board/*.c "$W"/src/*.c; do
  n=$(basename "$f" .c); [ "$n" = be_filelib ] && continue   # file library: no file system
  cc1 "$OPT" "${COMMON[@]}" -c "$f" -o "o/$n.o"
done
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=0 -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,berry.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o berry.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' berry.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('berry.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0l2228 berry opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN heap_bytes=$HEAP stack_bytes=$STACK static_ram=$((RAMUSED-HEAP-STACK))" | tee size.txt
echo "built $B/berry.out"
