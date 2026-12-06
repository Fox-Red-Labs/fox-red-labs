#!/bin/bash
# Build JerryScript for the LP-MSPM0G3519 (Cortex-M0+, 80 MHz, 512 kB flash, 128 kB RAM) with TI Arm Clang and the MSPM0 SDK DriverLib, no SysConfig, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/jerryscript/board/build_g3519.sh   -> out/jerryscript/board-g3519-<profile>/jerryscript.out, .map, build.log, size.txt
# Env: PROFILE (es.next | lean), HEAP_KB (engine heap, default 72), OPT (default -Os), STACK (bytes, default 30720), STACK_LIMIT_KB (default 26), DDIV_FIX (default 1: board/ddiv_fix.c), VM_HALT (1: Ctrl-C hook).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; HEAP_KB="${HEAP_KB:-72}"; STACK_LIMIT_KB="${STACK_LIMIT_KB:-26}"; . "$HERE/../flags.sh"
OPT="${OPT:--Os}"; STACK="${STACK:-30720}"
TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK and CC: MSPM0 SDK and TI Arm Clang
CLANG="$CC/bin/tiarmclang"
ARCH="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft"
OUT="${OUT:-$REPO/out/jerryscript/board-g3519-$PROFILE}"; B="$OUT"; mkdir -p "$B/o"
COMMON=($ARCH -D__MSPM0G3519__ -DFRL_G3519 -I"$PORT" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -std=gnu11)
cd "$B"; : > build.log
KEY="m0plus $PROFILE $HEAP_KB ${VM_HALT:-1} $STACK_LIMIT_KB $OPT $(cat "$PF" | md5 -q 2>/dev/null)"
[ "$(cat o/.key 2>/dev/null)" = "$KEY" ] || { rm -f o/*.o; echo "$KEY" > o/.key; }
cc1() { "$CLANG" "$@" >> build.log 2>&1 || echo "FAILED $*" >> build.log; }
export CLANG OPT JS FLAGSTR="${COMMON[*]} ${JFLAGS[*]} ${JINC[*]}"
printf '%s\0' $JSRC | xargs -0 -P 8 -n 1 bash -c 'f="$0"; o="o/$(echo "${f#$JS/}" | tr / _).o"; [ -f "$o" ] || "$CLANG" $OPT $FLAGSTR -c "$f" -o "$o" >> "log.$$" 2>&1 || echo "FAILED $f" >> "log.$$"'
cat log.* >> build.log 2>/dev/null; rm -f log.*
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g351x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" "${JFLAGS[@]}" "${JINC[@]}" -c "$PORT/engine.c" -o o/engine.o
cc1 "$OPT" "${COMMON[@]}" "${JFLAGS[@]}" "${JINC[@]}" -c "$HERE/board.c" -o o/board.o
[ "${DDIV_FIX:-1}" = 1 ] && cc1 -O2 "${COMMON[@]}" -c "$HERE/ddiv_fix.c" -o o/ddiv_fix.o
if grep -q '^FAILED' build.log; then echo "BUILD FAILED"; grep -E "error|^FAILED" build.log | head -12; exit 1; fi
# the SDK's linker file with one 128 kB RAM region (the two 64 kB banks are contiguous) and the stack size set
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/; /SRAM_BANK1/d; s/(SRAM_BANK0 .*length = )0x00010000/\10x00020000/" \
  "$SDK/source/ti/devices/msp/m0p/linker_files/ticlang/mspm0g3519.cmd" > linker.cmd
"$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on "-L$SDK/source" ./linker.cmd \
  -Wl,-m,jerryscript.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" "$SDK/source/ti/driverlib/lib/ticlang/m0p/mspm0gx51x/driverlib.a" -llibc.a -o jerryscript.out >> build.log 2>&1 || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -12; exit 1; }
sz() { python3 -c "import re,sys;m=open('jerryscript.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM_BANK0)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0g3519 jerryscript profile=$PROFILE opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN heap_kb=$HEAP_KB stack_bytes=$STACK stack_limit_kb=$STACK_LIMIT_KB static_ram_without_stack=$((RAMUSED-STACK))" | tee size.txt
echo "built $B/jerryscript.out"
