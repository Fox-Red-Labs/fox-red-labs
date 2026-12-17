#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Build the crashdump kit example for the LP-MSPM0L1306 or the LP-MSPM0C1104 (Cortex-M0+, TI Arm Clang, MSPM0 SDK, no RTOS). BUILD ONLY: never touches a probe.
#   board/build_small.sh <board id> [default|small]      board id: mspm0l1306 or mspm0c1104
#   default: the kit's own settings (32 stack words, 256 B crash stack).  small: WORDS (default 8) stack words, CSTACK (default 160) B crash stack.
# Env: OUT (default ./out-crashdump-small), STACK (main stack bytes, default 512 on the L1306, 128 on the C1104), WORDS, CSTACK, OPT (default -O1), NOKIT=1 (kit removed: baseline).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PORT="$(cd "$HERE/.." && pwd)"; REPO="$(cd "$PORT/../.." && pwd)"
BOARD="${1:?board id}"; MODE="${2:-default}"
case "$BOARD" in
  mspm0l1306) DEV=l130x; SDKB=LP_MSPM0L1306; STACKD=512; MAINC="$HERE/mspm0l1306/main.c";;
  mspm0c1104) DEV=c110x; SDKB=LP_MSPM0C1104; STACKD=128; MAINC="$HERE/mspm0c1104/main.c";;
  *) echo "unknown board $BOARD"; exit 2;;
esac
STACK="${STACK:-$STACKD}"; OPT="${OPT:--O1}"
WORDS="${WORDS:-8}"; CSTACK="${CSTACK:-160}"
KITD=(); [ "$MODE" = small ] && KITD=(-DCRASHDUMP_STACK_WORDS="$WORDS" -DCRASHDUMP_CRASH_STACK_BYTES="$CSTACK")
NAME="crashdump-$MODE"; [ "${NOKIT:-0}" = 1 ] && NAME="baseline"
OUT="${OUT:-$PWD/out-crashdump-small}/$BOARD"; mkdir -p "$OUT"
. "$REPO/tools/frl/toolpaths.sh"   # SDK and CC
CLANG="$CC/bin/tiarmclang"
SYSCFG_TOOL="$(python3 "$REPO/tools/frl/toolpath.py" sysconfig --version 1.28.0)" || exit 2
ARCH="-mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb"
B="$OUT/$NAME"; G="$OUT/gen"; rm -rf "$B"; mkdir -p "$B/o"
if [ ! -f "$G/ti_msp_dl_config.c" ] || ! cmp -s "$HERE/$BOARD/crashdump.syscfg" "$G/crashdump.syscfg"; then
  rm -rf "$G"; mkdir -p "$G"; cp "$HERE/$BOARD/crashdump.syscfg" "$G/"
  "$SYSCFG_TOOL" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$HERE/$BOARD/crashdump.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -8 "$G/sysconfig.log"; exit 1; }
fi
COMMON=(-mthumb $ARCH "@$G/device.opt" -I"$G" -I"$PORT/crashdump" "-I$SDK/source" "-I$SDK/source/third_party/CMSIS/Core/Include" -gdwarf-3 -std=gnu11 -DSTACK_BYTES="$STACK" ${KITD[@]+"${KITD[@]}"})
cd "$B"; : > build.log; ok=1
cc1() { echo "$CLANG $*" >> build.log; "$CLANG" "$@" >> build.log 2>&1 || ok=0; }
cc1 -O2 "${COMMON[@]}" -w -c "$G/ti_msp_dl_config.c" -o o/ti_msp_dl_config.o
cc1 -O2 "${COMMON[@]}" -w -c "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0${DEV}_ticlang.c" -o o/startup.o
if [ "${NOKIT:-0}" = 1 ]; then
  MAINC="$HERE/mspm0l1306/main.c"   # the shared source; the RAM range is not used without the kit
  sed -e 's/#include "crashdump.h"/#define crashdump_init(a,b,c,d,e) ((void)0)\n#define crashdump_pending() 0\n#define crashdump_soft_fault() for(;;){}\n#define crashdump_read(n) ((const uint32_t *) 0)\n#define crashdump_to_hex(a,b,c) 0\n#define crashdump_total_cycles() 0\n#define crashdump_clear() ((void)0)\n#define CRASHDUMP_CRASH_STACK_BYTES 0\nstatic uint32_t crashdump_state[1];/' "$MAINC" > nokit_main.c
  cc1 "$OPT" "${COMMON[@]}" -Wall -Wno-infinite-recursion -I"$(dirname "$MAINC")" -c nokit_main.c -o o/main.o
  WINDOW=0
else
  cc1 "$OPT" "${COMMON[@]}" -Wall -Wno-infinite-recursion -c "$MAINC" -o o/main.o
  cc1 -Os "${COMMON[@]}" -Wall -c "$PORT/crashdump/crashdump.c" -o o/crashdump.o
  [ $ok = 1 ] && WINDOW=$("$CC/bin/tiarmnm" -S o/crashdump.o | awk '$4=="crashdump_state"{print strtonum("0x"$2)}' 2>/dev/null)
  [ -n "${WINDOW:-}" ] || WINDOW=$("$CC/bin/tiarmnm" -S o/crashdump.o | python3 -c "import sys
for l in sys.stdin:
    p=l.split()
    if len(p)>=4 and p[3]=='crashdump_state': print(int(p[1],16))")
  WINDOW=$(( (WINDOW + 7) / 8 * 8 ))
fi
# Linker file: the SDK's, a NOINIT output section for the kit's block in its own window at the top of RAM (above the stack, so a stack
# that runs off its floor cannot overwrite it), and the stack size. The window is exactly the block's size rounded to 8 bytes.
python3 - "$G/device_linker.cmd" linker.cmd "$STACK" "$WINDOW" <<'PY'
import re, sys
src, dst, stack, window = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
t = open(src).read()
t = re.sub(r'--stack_size=\d+', '--stack_size=' + stack, t)
if window:
    m = re.search(r'(SRAM\s+\(RWX\)\s*:\s*origin = )(0x[0-9A-Fa-f]+)(, length = )(0x[0-9A-Fa-f]+)', t)
    org, ln = int(m.group(2), 16), int(m.group(4), 16)
    t = t[:m.start()] + "%s0x%08X%s0x%08X" % (m.group(1), org, m.group(3), ln - window) + t[m.end():]
    t = t.replace("BCR_CONFIG", "CRASHRAM       (RWX) : origin = 0x%08X, length = 0x%08X\n    BCR_CONFIG" % (org + ln - window, window), 1)
    t = re.sub(r'(\n\s*)\.bss(\s+):(\s+)> SRAM', r'\1.TI.noinit : type = NOINIT > CRASHRAM\1.bss\2:\3> SRAM', t, count=1)
open(dst, 'w').write(t)
PY
# Build id (BUILD-ID.md): a hash of every object and the linker file, linked in as the const crashdump_build_id. The kit's decoder
# reads the same symbol from the ELF and refuses a record whose id differs. Not made for the kit-removed baseline.
[ "${NOKIT:-0}" = 1 ] && IDKIT=0 || IDKIT=1
if [ $ok = 1 ] && [ "$IDKIT" = 1 ]; then
  python3 "$HERE/gen_build_id.py" build_id.c linker.cmd o/*.o | tee -a build.log || ok=0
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
KITRAM=$("$CC/bin/tiarmnm" -S o/crashdump.o 2>/dev/null | python3 -c "import sys
for l in sys.stdin:
    p=l.split()
    if len(p)>=4 and p[3]=='crashdump_state': print(int(p[1],16))" )
echo "$BOARD $NAME opt=$OPT flash_used=$FLUSED flash_len=$FLLEN sram_used=$RAMUSED sram_len=$RAMLEN crash_window=$WINDOW kit_block=${KITRAM:-0} main_stack=$STACK words=$([ "$MODE" = small ] && echo $WORDS || echo 32) crash_stack=$([ "$MODE" = small ] && echo $CSTACK || echo 256)" | tee size.txt
echo "built $B/$NAME.out"
