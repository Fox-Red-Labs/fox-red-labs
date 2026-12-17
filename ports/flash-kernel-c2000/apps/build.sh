#!/bin/bash
# Build a test application for the flash kernel, convert it to the SCI boot table with TI's hex tool, and make the expected flash image.
#   bash apps/build.sh <name> <id> <version> <blink ms> [blob words]    e.g. bash apps/build.sh app_a A 1.0.0 250
# Output in out/<name>/: <name>.out, <name>.map, <name>.txt (boot table, sci8, ASCII: what the host sends), <name>-flash.bin (the 256 kB image the flash must hold, 0xFF where unwritten), size.txt
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; N="$1"; ID="$2"; VER="$3"; MS="$4"; BLOB="${5:-0}"
C2K="${FRL_C2000WARE:-/Applications/ti/c2000ware_core_26_02_00_00}"
CGT="${FRL_C2000_CGT:-$(ls -d /Applications/ti/ccs*/ccs/tools/compiler/ti-cgt-c2000_* 2>/dev/null | tail -1)}"
OUT="$HERE/../out/$N"; rm -rf "$OUT"; mkdir -p "$OUT/obj"; cd "$OUT/obj"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=2 --c11 --gen_func_subsections=on --define=CPU1 --define=_FLASH --define=USE_PLL_SRC_XTAL --define=_LAUNCHXL_F2800137 --define=F280013x=1 --diag_suppress=10063 --diag_wrap=off -I$CGT/include -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
LOG="$OUT/build.log"; : > "$LOG"
cl() { "$CGT/bin/cl2000" $CF "$@" >> "$LOG" 2>&1 || { echo "BUILD FAILED"; grep -E "error" "$LOG" | head; exit 1; }; }
cl --define=APP_ID=$ID --define=APP_VERSION=\"$VER\" --define=BLINK_MS=$MS --define=BLOB_WORDS=$BLOB -c "$HERE/app.c"
cl -c "$C2K/device_support/f280013x/common/source/device.c"
cl -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
"$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=0x400 --heap_size=0 -i"$CGT/lib" -i"$C2K" --reread_libs --rom_model \
  -m "$OUT/$N.map" -o "$OUT/$N.out" *.obj "$HERE/f2800137_app.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> "$LOG" 2>&1 || { echo "LINK FAILED"; tail "$LOG"; exit 1; }
cd "$OUT"
# SCI boot table, 8-bit transfer, ASCII hex, sections aligned to 8 words as the kernel programs 8 words at a time (the options of TI's project file)
"$CGT/bin/hex2000" "$N.out" -boot -sci8 --boot_align_sect -a -o "$N.txt" >> "$LOG" 2>&1 || { echo "hex2000 boot failed"; tail "$LOG"; exit 1; }
"$CGT/bin/hex2000" "$N.out" --ti_txt --memwidth=16 --romwidth=16 -o "$N-tiTxt.txt" >> "$LOG" 2>&1
python3 - "$N" <<'PY'
import sys
n=sys.argv[1]; img=bytearray(b'\xff'*262144); a=0; words=0
for l in open(n+"-tiTxt.txt"):
    l=l.strip()
    if l.startswith('@'): a=int(l[1:],16)-0x100000   # byte address; flash starts at word 0x80000 = byte 0x100000
    elif l and not l.startswith('q'):
        for b in l.split(): img[a]=int(b,16); a+=1; words+=0.5
open(n+"-flash.bin","wb").write(img)
print("image_words_in_flash=%d"%words)
PY
echo "built $OUT/$N.out"
