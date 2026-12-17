#!/bin/bash
# nanoMODBUS (client and server) on the LAUNCHXL-F2800137 (C28x, 120 MHz, 36 kB RAM) with cl2000 25.11.1.LTS and C2000Ware 26.02. BUILD ONLY: never touches a probe or a board.
#   bash build.sh   -> out/modbus.out, modbus.map, build.log, size.txt (OUT overrides the folder)
# The library comes from third-party/nanomodbus, copied to out/lib and patched with patches/c28x.patch (the 16-bit char changes).
# Env: NOPATCH=1 builds the library without patches/c28x.patch (control run). OPT (default 2), STACKWORDS (default 0x800), FRL_C2000WARE and FRL_C2000_CGT override the tool folders (tools/frl/toolpath.py).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; NM="$REPO/third-party/nanomodbus"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
C2K="$(tp c2000ware --path)" || exit 2
CGT="$(tp c2000_cgt --path)" || exit 2
OUT="${OUT:-$HERE/out}"; LIB="$OUT/lib"; rm -rf "$OUT/o" "$LIB"; mkdir -p "$OUT/o" "$LIB"
python3 "$HERE/host/gen_vectors.py" > "$HERE/board/vectors.h" || exit 1
cp "$NM/nanomodbus.c" "$NM/nanomodbus.h" "$LIB/"
[ "${NOPATCH:-0}" = 1 ] || ( cd "$LIB" && patch -s -p1 < "$HERE/patches/c28x.patch" ) || { echo "PATCH FAILED"; exit 1; }   # NOPATCH=1: upstream files as they are (the control run)
cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=0 --c11 --gen_func_subsections=on --define=CPU1 --define=_FLASH --define=USE_PLL_SRC_XTAL --diag_suppress=10063 --diag_wrap=off -I$CGT/include"
NMF="${VLAFLAG-"--define=__STDC_NO_VLA__"} --preinclude=$HERE/board/nmbs_c28x.h --define=NMBS_SERVER_READ_DEVICE_IDENTIFICATION_DISABLED --define=NMBS_STRERROR_DISABLED -I$HERE/board -I$LIB"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; echo "cl2000 $*" >> build.log; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
cc main $NMF -c "$HERE/board/main.c"
cc nanomodbus $NMF -c "$LIB/nanomodbus.c"
cc hw $CW -I"$HERE/board" -c "$HERE/board/hw.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart $CW -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
if [ $ok = 1 ]; then "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=${STACKWORDS:-0x800} --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m modbus.map -o modbus.out o/*.obj "$HERE/board/f2800137_modbus.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved" build.log | head -${SHOW:-30}; exit 1; fi
grep -c "warning" build.log | sed 's/^/compiler warnings: /'
python3 - <<'PY' | tee size.txt
import re
m = open("modbus.map").read()
areas = {}
for r in re.finditer(r"^\s+(FLASH_MAIN|FLASH_LOW|BEGIN|RAMLS01|RAMM0|RAMM1)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", m, re.M):
    areas[r.group(1)] = (int(r.group(3), 16), int(r.group(4), 16))
fl = sum(areas.get(k, (0, 0))[1] for k in ("FLASH_MAIN", "FLASH_LOW", "BEGIN"))
ram = sum(areas.get(k, (0, 0))[1] for k in ("RAMLS01", "RAMM0", "RAMM1"))
print("f2800137 nanomodbus flash_used_words=%d flash_used_bytes=%d ram_used_words=%d ram_used_bytes=%d" % (fl, fl * 2, ram, ram * 2))
for k, v in areas.items(): print("  %s used=0x%x of 0x%x words" % (k, v[1], v[0]))
PY
echo "built $OUT/modbus.out"
