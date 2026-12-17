#!/bin/bash
# Build the loop firmware for the LAUNCHXL-F2800137 as a RAM image with the installed TI C2000 compiler (TMU and FPU on).
#   bash build.sh        ->  out/cmac.out, out/cmac.map, logs/size.txt
# Env: FRL_C2000WARE (C2000Ware core folder), FRL_C2000_CGT (ti-cgt-c2000 folder).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
C2K="${FRL_C2000WARE:-/Applications/ti/c2000ware_core_26_02_00_00}"
CGT="${FRL_C2000_CGT:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-c2000_* 2>/dev/null | tail -1)}"
OUT="$HERE/out"; rm -rf "$OUT/obj"; mkdir -p "$OUT/obj" "$HERE/logs"; cd "$OUT/obj"
CF="-v28 -ml -mt --float_support=fpu32 --tmu_support=tmu0 --abi=eabi --opt_level=2 --c11 --define=CPU1 --define=_LAUNCHXL_F2800137 --define=F280013x=1 --define=USE_PLL_SRC_XTAL --diag_suppress=10063 --diag_wrap=off -I$CGT/include -I$HERE/board -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
LOG="$OUT/build.log"; : > "$LOG"
for src in "$HERE/board/main.c" "$C2K/device_support/f280013x/common/source/device.c"; do
  "$CGT/bin/cl2000" $CF -c "$src" >> "$LOG" 2>&1 || { echo "compile failed: $src"; grep -E "error" "$LOG" | head; exit 1; }
done
"$CGT/bin/cl2000" $CF -z --entry_point _c_int00 --stack_size=0x300 --heap_size=0 -i"$CGT/lib" --reread_libs --rom_model \
  -m "$OUT/cmac.map" -o "$OUT/cmac.out" *.obj "$HERE/board/ram_lnk.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> "$LOG" 2>&1 || { echo "link failed"; tail "$LOG"; exit 1; }
python3 - "$OUT" "$CGT" > "$HERE/logs/size.txt" <<'PY'
import re,sys
o=sys.argv[1]; m=open(o+"/cmac.map").read(); tot=0
print("Loop firmware, RAM image. Words are 16-bit; bytes = 2 x words.")
for r in re.finditer(r"^\s+(RAMM0|RAMM1|RAMLS01)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s",m,re.M):
    u=int(r.group(4),16); tot+=u; print("  %-8s used=%d of %d words"%(r.group(1),u,int(r.group(3),16)))
print("ram_used_words=%d ram_used_bytes=%d"%(tot,tot*2))
print("flash_used_words=0 (nothing is written to flash)")
PY
cat "$HERE/logs/size.txt"; echo "built $OUT/cmac.out"
