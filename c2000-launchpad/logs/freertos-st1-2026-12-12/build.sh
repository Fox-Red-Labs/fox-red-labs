#!/bin/bash
# Build the ST1 test for RAM. BUILD ONLY: never touches a probe.
#   FRT=<clone of TexasInstruments/c2000ware-FreeRTOS> [ST1FIX=1] [OUT=dir] ./build.sh
# ST1FIX=1 compiles port.c with 0x8A1B in place of 0x8A18 (the value a switched-out task holds); nothing else differs.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
C2K="$(tp c2000ware --path)" || exit 2; CGT="$(tp c2000_cgt --path)" || exit 2
K="${FRT:?set FRT to the clone}/kernel/FreeRTOS/Source"; P="$K/portable/CCS/C2000_C28x"
OUT="${OUT:-$PWD/out-st1}"; rm -rf "$OUT"; mkdir -p "$OUT"; cd "$OUT"
CF="-v28 -ml -mt --float_support=fpu32 --abi=eabi --opt_level=2 --c99 --gen_func_subsections=on --define=CPU1 --define=USE_PLL_SRC_XTAL --define=_LAUNCHXL_F2800137 --define=F280013x=1 --diag_suppress=10063 --diag_wrap=off -I$CGT/include -I$HERE -I$K/include -I$P -I$C2K -I$C2K/device_support/f280013x/common/include -I$C2K/driverlib/f280013x/driverlib"
PORTC="$P/port.c"
if [ "${ST1FIX:-0}" = 1 ]; then
  sed -e 's|pxTopOfStack\[base++\] = 0x8A18;  // ST1|pxTopOfStack[base++] = 0x8A1B;  // ST1|' "$PORTC" > port.c
  cmp -s port.c "$PORTC" && { echo "the ST1 line was not found in port.c"; exit 1; }
  diff "$PORTC" port.c > port.diff; PORTC="$OUT/port.c"; CF="$CF --define=ST1FIX=1"
fi
: > build.log; ok=1
cc() { local o="$1"; shift; "$CGT/bin/cl2000" $CF "$@" --output_file=$o.obj >> build.log 2>&1 || { ok=0; echo "FAILED: $o" >> build.log; }; }
cc tasks -c "$K/tasks.c"; cc list -c "$K/list.c"; cc heap_4 -c "$K/portable/MemMang/heap_4.c"
cc port -c "$PORTC"; cc portasm -c "$P/portasm.asm"
cc st1test -c "$HERE/st1test.c"; cc st1isr -c "$HERE/st1isr.asm"
cc device -c "$C2K/device_support/f280013x/common/source/device.c"
cc codestart -c "$C2K/device_support/f280013x/common/source/f280013x_codestartbranch.asm"
[ $ok = 1 ] && { "$CGT/bin/cl2000" $CF -z --entry_point code_start --stack_size=0x200 --heap_size=0 -i"$CGT/lib" --reread_libs --rom_model -m st1.map -o st1.out *.obj "$HERE/st1_ram.cmd" -l"$C2K/driverlib/f280013x/driverlib/ccs/Release/driverlib.lib" -llibc.a >> build.log 2>&1 || ok=0; }
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -E "error|FAILED|undefined|overflow|cannot|unresolved|will not fit" build.log | head -25; exit 1; fi
echo "built $OUT/st1.out"; grep -E "^\.(portasm|text|bss|data|const|cinit) " st1.map
