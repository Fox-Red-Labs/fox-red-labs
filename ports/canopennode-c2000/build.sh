#!/bin/bash
# CANopenNode v4.1 on the LAUNCHXL-F2800137 (C28x, 120 MHz, 36 kB RAM) with cl2000 25.11.1.LTS and C2000Ware 26.02. BUILD ONLY: never touches a probe or a board.
#   bash build.sh   -> out/canopen.out, canopen.map, build.log, size.txt (OUT overrides the folder)
# The stack comes from third-party/canopennode, copied to out/stack and patched with patches/c28x.patch (the 16-bit char changes).
# Env: NOPATCH=1 builds the stack without patches/c28x.patch (control run). OPT (default 2), STACKWORDS (default 0x800), FRL_C2000WARE and FRL_C2000_CGT override the tool folders (tools/frl/toolpath.py).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; CON="$REPO/third-party/canopennode"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
C2K="$(tp c2000ware --path)" || exit 2
CGT="$(tp c2000_cgt --path)" || exit 2
OUT="${OUT:-$HERE/out}"; ST="$OUT/stack"; rm -rf "$OUT/o" "$ST"; mkdir -p "$OUT/o" "$ST/example"
python3 "$HERE/board/gen_od.py" >/dev/null || exit 1
cp -R "$CON/301" "$CON/303" "$CON/304" "$CON/305" "$CON/309" "$CON/extra" "$CON/storage" "$ST/"; cp "$CON/CANopen.c" "$CON/CANopen.h" "$ST/"; cp "$CON/example/CO_storageBlank.c" "$CON/example/CO_storageBlank.h" "$ST/example/"
[ "${NOPATCH:-0}" = 1 ] || ( cd "$ST" && patch -s -p1 < "$HERE/patches/c28x.patch" ) || { echo "PATCH FAILED"; exit 1; }   # NOPATCH=1: upstream files as they are (the control run)
cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=${OPT:-2} --opt_for_speed=0 --c11 --gen_func_subsections=on --define=CPU1 --define=_FLASH --define=USE_PLL_SRC_XTAL --define=CO_USE_GLOBALS --diag_suppress=10063 --diag_wrap=off -I$CGT/include"
CO_INC="-I$HERE/board -I$ST -I$ST/example"
CW="--define=_LAUNCHXL_F2800137 --define=F280013x=1 -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
: > build.log; ok=1
cc() { local o="$1"; shift; echo "cl2000 $*" >> build.log; "$CGT/bin/cl2000" $CF "$@" --output_file=o/$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
for f in "$HERE/board/main.c" "$HERE/board/CO_driver.c" "$HERE/board/OD.c" "$ST/example/CO_storageBlank.c" "$ST/storage/CO_storage.c" "$ST/CANopen.c" \
         "$ST"/301/CO_ODinterface.c "$ST"/301/CO_NMT_Heartbeat.c "$ST"/301/CO_HBconsumer.c "$ST"/301/CO_Emergency.c "$ST"/301/CO_SDOserver.c \
         "$ST"/301/CO_SDOclient.c "$ST"/301/CO_TIME.c "$ST"/301/CO_SYNC.c "$ST"/301/CO_PDO.c "$ST"/301/CO_fifo.c "$ST"/301/crc16-ccitt.c; do
  cc "$(basename "${f%.c}")" $CO_INC -c "$f"
done
cc hw $CW -I"$HERE/board" -c "$HERE/board/hw.c"
cc device_c $CW -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart $CW -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
if [ $ok = 1 ]; then "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=${STACKWORDS:-0x800} --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m canopen.map -o canopen.out o/*.obj "$HERE/board/f2800137_canopen.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved" build.log | head -${SHOW:-30}; exit 1; fi
grep -c "warning" build.log | sed 's/^/compiler warnings: /'
python3 - <<'PY' | tee size.txt
import re
m = open("canopen.map").read()
def sec(name):
    r = re.search(r"^\s*%s\s+\S+\s+(?:\w+\s+)?(\w+)\s+(\w+)" % re.escape(name), m, re.M)
    return None
# sizes from the map's section summary lines: "name  origin  length  used  ..." for memory areas
areas = {}
for r in re.finditer(r"^\s+(FLASH_MAIN|FLASH_LOW|BEGIN|RAMLS01|RAMM0|RAMM1)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s", m, re.M):
    areas[r.group(1)] = (int(r.group(3), 16), int(r.group(4), 16))
fl = sum(areas.get(k, (0, 0))[1] for k in ("FLASH_MAIN", "FLASH_LOW", "BEGIN"))
ram = sum(areas.get(k, (0, 0))[1] for k in ("RAMLS01", "RAMM0", "RAMM1"))
print("f2800137 canopennode flash_used_words=%d flash_used_bytes=%d ram_used_words=%d ram_used_bytes=%d" % (fl, fl * 2, ram, ram * 2))
for k, v in areas.items(): print("  %s used=0x%x of 0x%x words" % (k, v[1], v[0]))
PY
echo "built $OUT/canopen.out"
