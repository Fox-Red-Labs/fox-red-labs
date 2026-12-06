#!/bin/bash
# Build JerryScript for the LP-MSPM33C321A (Cortex-M33, 160 MHz, 256 kB RAM) with TI Arm Clang and the MSPM33 SDK DriverLib, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/jerryscript/board/build.sh   -> $OUT/jerryscript.out, .map, build.log, size.txt (OUT default out/jerryscript/board-<profile>)
# Env: PROFILE (es.next | lean | minimal), HEAP_KB (engine heap, default 160), OPT (default -Os), STACK (bytes, default 24576),
#      STACK_LIMIT_KB (engine stack limit, default 20), SYSCONFIG_DIR.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; . "$HERE/../flags.sh"
OPT="${OPT:--Os}"; STACK="${STACK:-24576}"
TOOLPATHS_FAMILY=mspm33-cc; . "$REPO/tools/frl/toolpaths.sh"   # SDK and CC: MSPM33 SDK and TI Arm Clang
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2   # FRL_SYSCONFIG or SYSCONFIG_DIR overrides
ARCH="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16"
OUT="${OUT:-$REPO/out/jerryscript/board-$PROFILE}"; B="$OUT"; G="$OUT/gen"; mkdir -p "$B/o" "$G"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/jerryscript.syscfg" "$G/jerryscript.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/jerryscript.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/jerryscript.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$PORT" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -std=gnu11)
cd "$B"; : > build.log
# engine objects are rebuilt when the profile, heap, stack limit or optimisation changes (the key file)
KEY="$PROFILE $HEAP_KB ${VM_HALT:-1} ${STACK_LIMIT_KB:-20} $OPT $(cat "$PF" | md5 -q 2>/dev/null)"
[ "$(cat o/.key 2>/dev/null)" = "$KEY" ] || { rm -f o/*.o; echo "$KEY" > o/.key; }
cc1() { "$CLANG" "$@" >> build.log 2>&1 || echo "FAILED $*" >> build.log; }
export CLANG OPT JS FLAGSTR="${COMMON[*]} ${JFLAGS[*]} ${JINC[*]}"
printf '%s\0' $JSRC | xargs -0 -P 8 -n 1 bash -c 'f="$0"; o="o/$(echo "${f#$JS/}" | tr / _).o"; [ -f "$o" ] || "$CLANG" $OPT $FLAGSTR -c "$f" -o "$o" >> "log.$$" 2>&1 || echo "FAILED $f" >> "log.$$"'
cat log.* >> build.log 2>/dev/null; rm -f log.*
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m33/startup_system_files/ticlang/startup_mspm33c321x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" "${JFLAGS[@]}" "${JINC[@]}" -c "$PORT/engine.c" -o o/engine.o
cc1 "$OPT" "${COMMON[@]}" "${JFLAGS[@]}" "${JINC[@]}" -c "$HERE/board.c" -o o/board.o
cc1 -O2 "${COMMON[@]}" -c "$HERE/ddiv_fix.c" -o o/ddiv_fix.o
if grep -q '^FAILED' build.log; then echo "BUILD FAILED"; grep -E "error|^FAILED" build.log | head -12; exit 1; fi
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
"$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
  -Wl,-m,jerryscript.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o jerryscript.out >> build.log 2>&1 || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -12; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' jerryscript.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('jerryscript.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm33c321a jerryscript profile=$PROFILE opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN heap_kb=$HEAP_KB stack_bytes=$STACK stack_limit_kb=${STACK_LIMIT_KB:-20} static_ram_without_stack=$((RAMUSED-STACK))" | tee size.txt
echo "built $B/jerryscript.out"
