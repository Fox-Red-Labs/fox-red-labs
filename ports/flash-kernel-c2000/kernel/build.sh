#!/bin/bash
# Build TI's SCI flash kernel for the F2800137 (C2000Ware example flash_kernel_ex3_sci_flash_kernel) as a RAM image, from the unchanged
# C2000Ware sources. Only the RAM configuration of TI's project file is built (CPU1_RAM): same flags, same files, same link file.
#   bash kernel/build.sh [out dir]   -> <out>/flash_kernel.out, flash_kernel.map, size.txt
# Env: FRL_C2000WARE = a full C2000Ware folder (needs driverlib/f280013x/examples/flash and libraries/flash_api); FRL_C2000_CGT = ti-cgt-c2000 folder.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
C2K="${FRL_C2000WARE:-$(ls -d /Applications/ti/c2000/C2000Ware_* /Applications/ti/c2000ware_core_* 2>/dev/null | while read d; do [ -d "$d/driverlib/f280013x/examples/flash" ] && echo "$d"; done | tail -1)}"
CGT="${FRL_C2000_CGT:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-c2000_* 2>/dev/null | tail -1)}"
[ -d "$C2K/driverlib/f280013x/examples/flash" ] || { echo "C2000Ware with the flash examples not found: set FRL_C2000WARE"; exit 2; }
[ -x "$CGT/bin/cl2000" ] || { echo "cl2000 not found: set FRL_C2000_CGT"; exit 2; }
OUT="${1:-$HERE/../out/kernel}"; rm -rf "$OUT"; mkdir -p "$OUT/obj" "$OUT/src"; OUT="$(cd "$OUT" && pwd)"
EX="$C2K/driverlib/f280013x/examples/flash"; DL="$C2K/driverlib/f280013x/driverlib"
cp "$EX"/flash_kernel_ex3_*.c "$EX"/flash_kernel_ex3_*.h "$EX"/flash_kernel_ex3_codestartbranch.asm "$EX"/cpu1bootrom.h "$EX"/flash_programming_f280013x.h "$OUT/src/"
BROM="$C2K/libraries/boot_rom/f280013x/revb/rom_sources/F280013x_ROM/bootROM/include"; FAPI="$C2K/libraries/flash_api/f280013x"
CF="--opt_level=off -v28 -ml -mt --define=CPU1 --cla_support=cla2 --float_support=fpu32 --define=CPU1 --diag_warning=225 --diag_suppress=10063 --diag_wrap=off \
 -I$C2K/device_support/f280013x/common/include -I$DL -I$DL/inc -I$BROM -I$FAPI/include/FlashAPI -I$OUT/src -I$CGT/include --define=_LAUNCHXL_F2800137"
cd "$OUT/obj"; : > "$OUT/build.log"
for f in flash_kernel_ex3_sci_flash_kernel flash_kernel_ex3_boot flash_kernel_ex3_erase flash_kernel_ex3_sci_get_function flash_kernel_ex3_verify flash_kernel_ex3_sci_boot; do
  "$CGT/bin/cl2000" $CF -c "$OUT/src/$f.c" >> "$OUT/build.log" 2>&1 || { echo "compile failed: $f"; tail -20 "$OUT/build.log"; exit 1; }
done
"$CGT/bin/cl2000" $CF -c "$OUT/src/flash_kernel_ex3_codestartbranch.asm" >> "$OUT/build.log" 2>&1 || { echo "asm failed"; tail "$OUT/build.log"; exit 1; }
"$CGT/bin/cl2000" $CF -c "$C2K/device_support/f280013x/common/source/device.c" >> "$OUT/build.log" 2>&1 || { echo "device.c failed"; exit 1; }
"$CGT/bin/cl2000" $CF -c "$DL/dcsm.c" >> "$OUT/build.log" 2>&1 || { echo "dcsm.c failed"; exit 1; }
"$CGT/bin/cl2000" $CF -z -I"$FAPI/lib" --entry_point code_start --stack_size=0x200 --heap_size=0x100 -i"$CGT/lib" --reread_libs --rom_model \
  -m "$OUT/flash_kernel.map" -o "$OUT/flash_kernel.out" *.obj "$C2K/device_support/f280013x/common/cmd/280013x_flash_kernel_ram_lnk.cmd" \
  "$FAPI/lib/FAPI_F280013x_EABI_v2.00.10.lib" "$DL/ccs/Debug/driverlib.lib" -llibc.a >> "$OUT/build.log" 2>&1 || { echo "link failed"; tail -25 "$OUT/build.log"; exit 1; }
python3 - "$OUT" <<'PY'
import re,sys
o=sys.argv[1]; m=open(o+"/flash_kernel.map").read()
tot=0
for r in re.finditer(r"^\s+(BEGIN|BOOT_RSVD|RAMM0|RAMM1|RAMLS0|RAMLS1)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s",m,re.M):
    u=int(r.group(4),16); tot+=u; print("  %s used=0x%x of 0x%x words"%(r.group(1),u,int(r.group(3),16)))
print("kernel ram_used_words=%d ram_used_bytes=%d"%(tot,tot*2))
PY
echo "built $OUT/flash_kernel.out"
