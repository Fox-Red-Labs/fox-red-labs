#!/bin/bash
# Build the crashdump kit's example for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM) with TI Arm Clang and the MSPM0 SDK, no RTOS.
# BUILD ONLY: never touches a probe or a board.
#   ports/crashdump-mspm0/build.sh            -> $OUT/crashdump.out, .map, size.txt          (OUT default ./out-crashdump)
#   ports/crashdump-mspm0/build.sh flash      -> same with CRASHDUMP_ENABLE_FLASH=1 (compile and link check only; output crashdump-flash.out)
#   ports/crashdump-mspm0/build.sh baseline   -> the example with the kit removed (every fault goes to the SDK's default handler): size baseline
# Env: OPT (default -O1), STACK (main stack bytes, default 1024), SYSCONFIG_DIR.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
MODE="${1:-normal}"
OUT="${OUT:-$PWD/out-crashdump}"; mkdir -p "$OUT"
OPT="${OPT:--O1}"; STACK="${STACK:-1024}"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL=""; [ -n "${SYSCONFIG_DIR:-}" ] && SYSCFG_TOOL="$SYSCONFIG_DIR/sysconfig_cli.sh"
[ -x "$SYSCFG_TOOL" ] || SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
NAME=crashdump; EXTRA=(); KIT=1
[ "$MODE" = flash ] && { NAME=crashdump-flash; EXTRA=(-DCRASHDUMP_ENABLE_FLASH=1); }
[ "$MODE" = baseline ] && { NAME=baseline; KIT=0; }
B="$OUT/$NAME"; G="$OUT/gen"; rm -rf "$B"; mkdir -p "$B/o" "$G"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/board/crashdump.syscfg" "$G/crashdump.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/board/crashdump.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/board/crashdump.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$HERE/crashdump" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -DSTACK_BYTES="$STACK" ${EXTRA[@]+"${EXTRA[@]}"})
[ $KIT = 0 ] && COMMON+=(-DNO_KIT)
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -w -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -w -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0l222x_ticlang.c" -o o/startup.o
cc1 "$OPT" "${COMMON[@]}" -Wall -Wno-infinite-recursion -c "$HERE/board/main.c" -o o/main.o
if [ $KIT = 1 ]; then
  cc1 -Os "${COMMON[@]}" -Wall -c "$HERE/crashdump/crashdump.c" -o o/crashdump.o
  [ "$MODE" = flash ] && cc1 -Os "${COMMON[@]}" -w -c "$HERE/board/flash_hook.c" -o o/flash_hook.o
fi
# linker file: the SDK's, plus a .TI.noinit output section that start-up does not clear (type = NOINIT), and the stack size.
# PROTECT=1 (default): the section sits in its own 640-byte window at the top of RAM, above the stack, so a stack that runs off its
# floor cannot overwrite the kit's block. PROTECT=0: .TI.noinit goes after .data in the ordinary RAM region.
PROTECT="${PROTECT:-1}"
python3 - "$G/device_linker.cmd" linker.cmd "$STACK" "$PROTECT" <<'PY'
import re, sys
src, dst, stack, protect = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
t = open(src).read()
t = re.sub(r'--stack_size=\d+', '--stack_size=' + stack, t)
if protect == "1":
    t = re.sub(r'(SRAM\s+\(RWX\)\s*:\s*origin = 0x20200000, length = )0x00008000', r'\g<1>0x00007D80', t)
    t = t.replace("BCR_CONFIG", "CRASHRAM       (RWX) : origin = 0x20207D80, length = 0x00000280\n    BCR_CONFIG", 1)
    t = re.sub(r'(\n\s*)\.bss(\s+):(\s+)> SRAM', r'\1.TI.noinit : type = NOINIT > CRASHRAM\1.bss\2:\3> SRAM', t, count=1)
else:
    t = re.sub(r'(\n\s*)\.bss(\s+):(\s+)> SRAM', r'\1.TI.noinit : type = NOINIT > SRAM\1.bss\2:\3> SRAM', t, count=1)
open(dst, 'w').write(t)
PY
# Build id (BUILD-ID.md): a hash of every object and the linker file, linked in as the const crashdump_build_id. The kit's decoder
# reads the same symbol from the ELF and refuses a record whose id differs. Not made for the kit-removed baseline.
IDKIT=$KIT
if [ $ok = 1 ] && [ "$IDKIT" = 1 ]; then
  python3 "$HERE/board/gen_build_id.py" build_id.c linker.cmd o/*.o | tee -a build.log || ok=0
  cc1 -Os "${COMMON[@]}" -Wall -c build_id.c -o o/build_id.o
fi
if [ $ok = 1 ]; then
  "$CLANG" $ARCH -Wl,-u,_c_int00 o/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" ./linker.cmd \
    -Wl,-m,$NAME.map -Wl,--rom_model -Wl,--warn_sections "-L$CC/lib" -llibc.a -o $NAME.out >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
grep -E '^ +(BCR|BSL)_CONFIG ' $NAME.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
sz() { python3 -c "import re,sys;m=open('$NAME.map').read();r=re.search(r'^\s+%s\s+(\w+)\s+(\w+)\s+(\w+)'%sys.argv[1],m,re.M);print(int(r.group(2),16),int(r.group(3),16))" "$1"; }
read RAMLEN RAMUSED <<< "$(sz SRAM)"; read FLLEN FLUSED <<< "$(sz FLASH)"
echo "mspm0l2228 crashdump mode=$MODE opt=$OPT flash_used=$FLUSED flash_len=$FLLEN ram_used=$RAMUSED ram_len=$RAMLEN stack_bytes=$STACK" | tee size.txt
echo "built $B/$NAME.out"
