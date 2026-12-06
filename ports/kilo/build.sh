#!/bin/bash
# Build Kilo (antirez/kilo) for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM) with TI Arm Clang and the MSPM0 SDK DriverLib, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/kilo/build.sh        -> $OUT/kilo.out, kilo.map, build.log, size.txt        (OUT default ./out-kilo)
#   ports/kilo/build.sh mac    -> $OUT/kilo-mac: upstream kilo.c, unmodified, for this Mac (reference for the line count and the host script's own checks)
# Env: NOPATCH=1 builds without the added line (to show what upstream does at the limit). OPT (default -Os), BAUD (default 115200), FILE (bytes of RAM file, default 4096), STACK (bytes of C stack, default 3072), SYSCONFIG_DIR.
# The heap takes all the RAM that is left: the build links once with a small heap, reads the static size from the map, then sets the heap to fill 32 kB.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; KT="$REPO/third-party/kilo"
OUT="${OUT:-$PWD/out-kilo}"; mkdir -p "$OUT"
if [ "${1:-}" = mac ]; then
  cc -O2 -w -o "$OUT/kilo-mac" "$KT/kilo.c" && echo "built $OUT/kilo-mac (upstream kilo.c, unmodified)"; exit $?
fi
OPT="${OPT:--Os}"; BAUD="${BAUD:-115200}"; FILE="${FILE:-4096}"; STACK="${STACK:-3072}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2   # FRL_SYSCONFIG or SYSCONFIG_DIR overrides
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
B="$OUT"; G="$OUT/gen"; W="$OUT/work"; rm -rf "$B/o" "$W"; mkdir -p "$B/o" "$G" "$W"
# the baud rate lives in the SysConfig file
sed -E "s/^UART1.targetBaudRate .*/UART1.targetBaudRate           = $BAUD;/" "$HERE/board/kilo.syscfg" > "$B/kilo.syscfg.new"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$B/kilo.syscfg.new" "$G/kilo.syscfg"; then
  find "$G" -mindepth 1 -delete; cp "$B/kilo.syscfg.new" "$G/kilo.syscfg"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$G/kilo.syscfg" > "$B/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$B/sysconfig.log"; exit 1; }
fi
cp "$KT/kilo.c" "$W/kilo.c"; [ -n "${NOPATCH:-}" ] || ( cd "$W" && patch -p1 < "$HERE/board/kilo.patch" > "$B/patch.log" 2>&1 ) || { echo "PATCH FAILED"; cat "$B/patch.log"; exit 1; }
cp "$HERE"/board/*.c "$HERE"/board/*.h "$W/"
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$HERE/board/shim" -I"$G" -I"$W" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -w -std=gnu11 -ffunction-sections -fdata-sections -DBAUD="$BAUD" -DFILE_BYTES="$FILE" -DZB_STACK_BYTES="$STACK")
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c" -o o/startup.o
for n in board posix main kilo_wrap; do cc1 "$OPT" "${COMMON[@]}" -c "$W/$n.c" -o "o/$n.o"; done
sed -E "s/^--stack_size=[0-9]+/--stack_size=$STACK/" "$G/device_linker.cmd" > linker.cmd
link() {  # link <heap bytes>
  cc1 "$OPT" "${COMMON[@]}" -DFRL_HEAP_BYTES="$1" -c "$W/frl_heap.c" -o o/frl_heap.o
  [ $ok = 1 ] && "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -Wl,--heap_size=0 -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,kilo.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o kilo.out >> build.log 2>&1 || ok=0
}
sz() { python3 -c "import re,sys;m=open('kilo.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
HEAP="${HEAP:-}"
if [ -z "$HEAP" ]; then
  link 2048
  [ $ok = 1 ] || { echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; }
  read RAMLEN RAMUSED <<< "$(sz SRAM)"
  HEAP=$(( (RAMLEN - (RAMUSED - 2048)) & ~7 ))
fi
link "$HEAP"
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' kilo.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0l2228 kilo opt=$OPT baud=$BAUD flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN heap_bytes=$HEAP file_bytes=$FILE stack_bytes=$STACK static_ram=$((RAMUSED-HEAP-STACK))" | tee size.txt
echo "built $B/kilo.out"
