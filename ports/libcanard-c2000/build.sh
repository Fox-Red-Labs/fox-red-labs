#!/bin/bash
# libcanard v5 checks on the LAUNCHXL-F2800137 (C28x, 120 MHz, 36 kB RAM) with cl2000 25.11.1.LTS and C2000Ware 26.02. BUILD ONLY: never touches a probe or a board.
#   bash build.sh   -> out/canard.out, canard.map, build.log, size.txt (OUT overrides the folder)
# The library comes from third-party/libcanard, copied to out/lib. If patches/c28x.patch exists it is applied to the copy; NOPATCH=1 skips it (the control run on the stock source).
# Env: OPT (default 2), STACKWORDS (default 0x800), FRL_C2000WARE and FRL_C2000_CGT name the tool folders if they are not under /Applications/ti. SHOW (default 30) limits the error lines printed.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LC="$REPO/third-party/libcanard"
C2K="${FRL_C2000WARE:-/Applications/ti/c2000ware_core_26_02_00_00}"
CGT="${FRL_C2000_CGT:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-c2000_* 2>/dev/null | tail -1)}"
[ -d "$C2K/driverlib" ] || { echo "C2000Ware not found: set FRL_C2000WARE to its folder"; exit 2; }
[ -x "$CGT/bin/cl2000" ] || { echo "cl2000 not found: set FRL_C2000_CGT to the ti-cgt-c2000 folder"; exit 2; }
OUT="${OUT:-$HERE/out}"; LIB="$OUT/lib"; rm -rf "$OUT/o" "$LIB"; mkdir -p "$OUT/o" "$LIB"
cp "$LC"/libcanard/canard.[ch] "$LC"/lib/cavl2/cavl2.h "$LIB/"
if [ "${NOPATCH:-0}" != 1 ] && [ -f "$HERE/patches/c28x.patch" ]; then ( cd "$LIB" && patch -s -p1 < "$HERE/patches/c28x.patch" ) || { echo "PATCH FAILED"; exit 1; }; fi
cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=0 --c11 --gen_func_subsections=on --define=CPU1 --define=_FLASH --define=USE_PLL_SRC_XTAL --diag_suppress=10063 --diag_wrap=off -I$CGT/include"
CC="--define=CANARD_IFACE_COUNT=1 --define=CANARD_CONFIG_HEADER=\"canard_config.h\" -I$LIB -I$HERE/board"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; echo "cl2000 $*" >> build.log; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
cc canard $CC -c "$LIB/canard.c"
cc test_core $CC -c "$HERE/board/test_core.c"
cc main $CC -I$C2K/driverlib/f280013x/driverlib -c "$HERE/board/main.c"
cc hw $CW -I"$HERE/board" -c "$HERE/board/hw.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart $CW -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
if [ $ok = 1 ]; then "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=${STACKWORDS:-0x800} --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m canard.map -o canard.out o/*.obj "$HERE/board/f2800137_canard.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved" build.log | head -${SHOW:-30}; exit 1; fi
{ grep -c "warning" build.log | sed 's/^/compiler warnings: /'
python3 - <<'PY'
import re
m = open("canard.map").read()
areas = {}
for r in re.finditer(r"^\s+(FLASH_MAIN|FLASH_LOW|BEGIN|RAMLS01|RAMM0|RAMM1)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", m, re.M):
    areas[r.group(1)] = (int(r.group(3), 16), int(r.group(4), 16))
fl = sum(areas.get(k, (0, 0))[1] for k in ("FLASH_MAIN", "FLASH_LOW", "BEGIN"))
ram = sum(areas.get(k, (0, 0))[1] for k in ("RAMLS01", "RAMM0", "RAMM1"))
print("f2800137 libcanard flash_used_words=%d flash_used_bytes=%d ram_used_words=%d ram_used_bytes=%d" % (fl, fl * 2, ram, ram * 2))
for k, v in areas.items(): print("  %s used=0x%x of 0x%x words" % (k, v[1], v[0]))
PY
} | tee size.txt
echo "built $OUT/canard.out"
