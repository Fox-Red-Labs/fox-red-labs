#!/bin/bash
# littlefs v2.11.3 on the LAUNCHXL-F2800137 (C28x, 120 MHz, 36 kB RAM) with cl2000 25.11.1.LTS and C2000Ware 26.02. BUILD ONLY: never touches a probe or a board.
#   bash build.sh   -> out/lfs.out, lfs.map, build.log, size.txt (OUT overrides the folder)
# The library comes from third-party/littlefs, copied to out/lfs and patched with patches/c28x.patch (the 16-bit char changes).
# Env: NOPATCH=1  builds the library as upstream has it (control 1: stops on the missing uint8_t).
#      NAIVE=1    adds only the 8-bit typedefs to the unpatched library (control 2: builds, runs, gives wrong answers).
#      OPT (default 2), STACKWORDS (default 0x800); FRL_C2000WARE and FRL_C2000_CGT override the tool folders (tools/frl/toolpath.py).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; LFS="$REPO/third-party/littlefs"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
C2K="$(tp c2000ware --path)" || exit 2
CGT="$(tp c2000_cgt --path)" || exit 2
OUT="${OUT:-$HERE/out}"; ST="$OUT/lfs"; rm -rf "$OUT/o" "$ST"; mkdir -p "$OUT/o" "$ST"
cp "$LFS/lfs.c" "$LFS/lfs.h" "$LFS/lfs_util.c" "$LFS/lfs_util.h" "$ST/"
[ "${NOPATCH:-0}" = 1 ] || ( cd "$ST" && patch -s -p1 < "$HERE/patches/c28x.patch" ) || { echo "PATCH FAILED"; exit 1; }
cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=0 --c11 --gen_func_subsections=on --define=CPU1 --define=_FLASH --define=USE_PLL_SRC_XTAL --diag_suppress=10063 --diag_wrap=off -I$CGT/include"
LF="--define=LFS_NO_MALLOC --define=LFS_NO_DEBUG --define=LFS_NO_WARN --define=LFS_NO_ERROR --define=LFS_NO_ASSERT -I$ST -I$HERE/board"
[ "${NAIVE:-0}" = 1 ] && LF="$LF --preinclude=$HERE/board/naive_types.h"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; echo "cl2000 $*" >> build.log; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
cc main $LF -c "$HERE/board/main.c"
cc lfs $LF -c "$ST/lfs.c"
cc lfs_util $LF -c "$ST/lfs_util.c"
cc hw $CW -I"$HERE/board" -c "$HERE/board/hw.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart $CW -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
if [ $ok = 1 ]; then "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=${STACKWORDS:-0x800} --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m lfs.map -o lfs.out o/*.obj "$HERE/board/f2800137_littlefs.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved" build.log | head -${SHOW:-30}; exit 1; fi
grep -c "warning" build.log | sed 's/^/compiler warnings: /'
python3 - <<'PY' | tee size.txt
import re
m = open("lfs.map").read()
areas = {}
for r in re.finditer(r"^\s+(FLASH_MAIN|FLASH_LOW|BEGIN|RAMLS_A|RAMLS_B|RAMM0|RAMM1)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", m, re.M):
    areas[r.group(1)] = (int(r.group(3), 16), int(r.group(4), 16))
fl = sum(areas.get(k, (0, 0))[1] for k in ("FLASH_MAIN", "FLASH_LOW", "BEGIN"))
ram = sum(areas.get(k, (0, 0))[1] for k in ("RAMLS_A", "RAMLS_B", "RAMM0", "RAMM1"))
print("f2800137 littlefs flash_used_words=%d flash_used_bytes=%d ram_used_words=%d ram_used_bytes=%d" % (fl, fl * 2, ram, ram * 2))
for k, v in areas.items(): print("  %s used=0x%x of 0x%x words" % (k, v[1], v[0]))
PY
echo "built $OUT/lfs.out"
