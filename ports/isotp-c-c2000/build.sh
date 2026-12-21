#!/bin/bash
# isotp-c on the LAUNCHXL-F2800137 as a RAM image, with cl2000 and C2000Ware. BUILD ONLY: never touches a probe or a board.
#   bash build.sh           -> out/isotp.out, isotp.map, build.log, size.txt
#   STOCK=1 bash build.sh   -> out-stock/: the same image without the byte-order define (the control run)
# Env: OPT (default 2), FRL_C2000WARE and FRL_C2000_CGT name the tool folders if they are not under /Applications/ti.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LC="$REPO/third-party/isotp-c"
C2K="${FRL_C2000WARE:-/Applications/ti/c2000ware_core_26_02_00_00}"
CGT="${FRL_C2000_CGT:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-c2000_* 2>/dev/null | tail -1)}"
[ -d "$C2K/driverlib" ] || { echo "C2000Ware not found: set FRL_C2000WARE to its folder"; exit 2; }
[ -x "$CGT/bin/cl2000" ] || { echo "cl2000 not found: set FRL_C2000_CGT to the ti-cgt-c2000 folder"; exit 2; }
OUT="$HERE/out"; ORDER="--define=ISOTP_BYTE_ORDER_LITTLE_ENDIAN"; [ "${STOCK:-0}" = 1 ] && { OUT="$HERE/out-stock"; ORDER=""; }
rm -rf "$OUT"; mkdir -p "$OUT/o" "$OUT/src"
# the library's sources next to this port's isotp_config.h, so its quoted include finds ours; no library file is edited
cp "$LC"/isotp.c "$LC"/isotp.h "$LC"/isotp_defines.h "$LC"/isotp_user.h "$HERE/board/isotp_config.h" "$OUT/src/"
cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=0 --c11 --gen_func_subsections=on --define=CPU1 --define=NDEBUG --define=USE_PLL_SRC_XTAL $ORDER --diag_suppress=10063 --diag_wrap=off -I$CGT/include"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
PRE="--preinclude=$HERE/board/c28x_types.h"
cc isotp $PRE -Isrc -c src/isotp.c
cc main $PRE -Isrc -I"$HERE/board" -c "$HERE/board/main.c"
cc hw $CW -I"$HERE/board" -c "$HERE/board/hw.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
[ $ok = 1 ] && { "$CGT/bin/cl2000" $CF -z --entry_point _c_int00 --stack_size=0x3F0 --heap_size=0 -i"$CGT/lib" --reread_libs --rom_model \
  -m isotp.map -o isotp.out o/*.obj "$HERE/board/ram_lnk.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; }
[ $ok = 1 ] || { echo "BUILD FAILED"; grep -E "error|FAILED|undefined|unresolved|placement" build.log | head -30; exit 1; }
python3 - <<'PY' | tee size.txt
import re
m = open("isotp.map").read(); tot = 0
print("compiler warnings: %d" % open("build.log").read().count("warning"))
for r in re.finditer(r"^\s+(RAMM0|RAMM1|RAMLS01)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", m, re.M):
    u = int(r.group(4), 16); tot += u; print("  %-8s used=%d of %d words" % (r.group(1), u, int(r.group(3), 16)))
print("ram_used_words=%d ram_used_bytes=%d (code, data and stack; nothing in flash)" % (tot, tot * 2))
def mod(name):
    r = re.search(r"^\s+%s\s+(\d+)\s+(\d+)\s+(\d+)\s*$" % re.escape(name), m, re.M)
    return tuple(int(x) for x in r.groups()) if r else None
for n in ("isotp.obj", "main.obj", "hw.obj"): print("  %s code, const, data in words: %s" % (n, mod(n)))
PY
echo "built $OUT/isotp.out"
