#!/bin/bash
# nanopb (protocol buffers in C) checks on the LAUNCHXL-F2800137 (C28x, 120 MHz, 36 kB RAM) with cl2000 25.11.1.LTS and C2000Ware 26.02. BUILD ONLY: never touches a probe or a board.
#   bash build.sh   -> out/nanopb.out, nanopb.map, build.log, size.txt (OUT overrides the folder)
# The library comes from third-party/nanopb, copied to out/lib. If patches/c28x.patch exists it is applied to the copy; NOPATCH=1 skips it (the control run on the stock source).
# The generated gen/stress.pb.c and gen/stress.pb.h are in the folder (made by nanopb's generator, see README); the build does not need the generator.
# Env: NOCONFIG=1 builds without the two settings (stops with the stock errors). OPT (default 2), STACKWORDS (default 0x800), FRL_C2000WARE and FRL_C2000_CGT name the tool folders if they are not under /Applications/ti.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; NP="$REPO/third-party/nanopb"
C2K="${FRL_C2000WARE:-/Applications/ti/c2000ware_core_26_02_00_00}"
CGT="${FRL_C2000_CGT:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-c2000_* 2>/dev/null | tail -1)}"
[ -d "$C2K/driverlib" ] || { echo "C2000Ware not found: set FRL_C2000WARE to its folder"; exit 2; }
[ -x "$CGT/bin/cl2000" ] || { echo "cl2000 not found: set FRL_C2000_CGT to the ti-cgt-c2000 folder"; exit 2; }
OUT="${OUT:-$HERE/out}"; LIB="$OUT/lib"; rm -rf "$OUT/o" "$LIB"; mkdir -p "$OUT/o" "$LIB"
cp "$NP"/pb.h "$NP"/pb_common.[ch] "$NP"/pb_decode.[ch] "$NP"/pb_encode.[ch] "$LIB/"
if [ "${NOPATCH:-0}" != 1 ] && [ -f "$HERE/patches/c28x.patch" ]; then ( cd "$LIB" && patch -s -p1 < "$HERE/patches/c28x.patch" ) || { echo "PATCH FAILED"; exit 1; }; fi
cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=0 --c11 --gen_func_subsections=on --define=CPU1 --define=_FLASH --define=USE_PLL_SRC_XTAL --diag_suppress=10063 --diag_wrap=off -I$CGT/include"
NPCFG="--preinclude=$HERE/board/nanopb_c28x.h --define=PB_NO_STATIC_ASSERT=1"   # the two build settings the port needs; NOCONFIG=1 leaves them out (shows the stock failure)
[ "${NOCONFIG:-0}" = 1 ] && NPCFG=""
NPF="$NPCFG -I$HERE/gen -I$HERE/board -I$LIB"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; echo "cl2000 $*" >> build.log; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
cc main $NPF -c "$HERE/board/main.c"
cc test_core $NPF -c "$HERE/board/test_core.c"
cc stress_pb $NPF -c "$HERE/gen/stress.pb.c"
cc pb_common $NPF -c "$LIB/pb_common.c"
cc pb_encode $NPF -c "$LIB/pb_encode.c"
cc pb_decode $NPF -c "$LIB/pb_decode.c"
cc hw $CW -I"$HERE/board" -c "$HERE/board/hw.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart $CW -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
if [ $ok = 1 ]; then "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=${STACKWORDS:-0x800} --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m nanopb.map -o nanopb.out o/*.obj "$HERE/board/f2800137_nanopb.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved" build.log | head -${SHOW:-30}; exit 1; fi
{ grep -c "warning" build.log | sed 's/^/compiler warnings: /'
python3 - <<'PY'
import re
m = open("nanopb.map").read()
areas = {}
for r in re.finditer(r"^\s+(FLASH_MAIN|FLASH_LOW|BEGIN|RAMLS01|RAMM0|RAMM1)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", m, re.M):
    areas[r.group(1)] = (int(r.group(3), 16), int(r.group(4), 16))
fl = sum(areas.get(k, (0, 0))[1] for k in ("FLASH_MAIN", "FLASH_LOW", "BEGIN"))
ram = sum(areas.get(k, (0, 0))[1] for k in ("RAMLS01", "RAMM0", "RAMM1"))
print("f2800137 nanopb flash_used_words=%d flash_used_bytes=%d ram_used_words=%d ram_used_bytes=%d" % (fl, fl * 2, ram, ram * 2))
for k, v in areas.items(): print("  %s used=0x%x of 0x%x words" % (k, v[1], v[0]))
PY
} | tee size.txt
echo "built $OUT/nanopb.out"
