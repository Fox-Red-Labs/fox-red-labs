#!/bin/bash
# Build mojozork (Z-machine interpreter) with Zork I for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM) with TI Arm Clang
# and the MSPM0 SDK DriverLib, no RTOS.  BUILD ONLY: never touches a probe or a board.
#   ports/zork/build.sh        -> $OUT/zork.out, zork.map, build.log, size.txt        (OUT default ./out-zork)
#   ports/zork/build.sh mac    -> $OUT/mojozork-ref: the UNMODIFIED upstream interpreter built for this Mac (the reference for the diff)
# Env: OPT (default -Os), STACK (bytes, default 3072), HEAP (bytes, default 2048), SYSCONFIG_DIR, STORY (story file; default third-party/zork1/zork1.z3).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; MZ="$REPO/third-party/mojozork"
STORY="${STORY:-$REPO/third-party/zork1/zork1.z3}"
OUT="${OUT:-$PWD/out-zork}"; mkdir -p "$OUT"
if [ "${1:-}" = mac ]; then
  clang -O2 -o "$OUT/mojozork-ref" "$MZ/mojozork.c" 2> "$OUT/mac-build.log" || { echo "MAC BUILD FAILED"; tail "$OUT/mac-build.log"; exit 1; }
  echo "built $OUT/mojozork-ref (upstream mojozork.c, unmodified)"; exit 0
fi
OPT="${OPT:--Os}"; HEAP="${HEAP:-2048}"; STACK="${STACK:-3072}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2   # FRL_SYSCONFIG or SYSCONFIG_DIR overrides
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
B="$OUT"; G="$OUT/gen"; rm -rf "$B/o"; mkdir -p "$B/o" "$G" "$B/src"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/board/zork.syscfg" "$G/zork.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/board/zork.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/zork.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
# the story as a C array, and the board's copy of mojozork.c: upstream plus board/mojozork-board.patch
python3 "$HERE/board/gen_story.py" "$STORY" "$B/src" || exit 1
cp "$HERE"/board/zboard.h "$HERE"/board/zmain.inc "$HERE"/board/board.h "$B/src/"
patch -s -o "$B/src/mojozork.c" "$MZ/mojozork.c" "$HERE/board/mojozork-board.patch" || { echo "PATCH FAILED"; exit 1; }
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$B/src" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -DZB_STACK_BYTES="$STACK")
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -w -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -w -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" -w -c "$HERE/board/board.c" -o o/board.o
cc1 "$OPT" "${COMMON[@]}" -w -c "$B/src/zstory.c" -o o/zstory.o
cc1 "$OPT" "${COMMON[@]}" -DFRL_BOARD -Wno-unused-variable -c "$B/src/mojozork.c" -o o/mojozork.o
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=$HEAP -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,zork.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o zork.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' zork.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('zork.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
STORYB=$(stat -f %z "$STORY")
echo "mspm0l2228 zork opt=$OPT flash_used=$FLUSED flash_len=$FLLEN story_bytes=$STORYB interpreter_bytes=$((FLUSED-STORYB)) ram_used=$RAMUSED ram_len=$RAMLEN heap_bytes=$HEAP stack_bytes=$STACK static_ram=$((RAMUSED-HEAP-STACK))" | tee size.txt
echo "built $B/zork.out"
