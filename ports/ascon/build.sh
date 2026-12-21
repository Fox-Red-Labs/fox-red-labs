#!/bin/bash
# Build the Ascon test for one board. BUILD ONLY: never touches a probe or a board. SPDX-License-Identifier: BSD-3-Clause
#   bash build.sh <host|mspm0g3507|mspm33c321a|am243x|f2800137> [O2|Os|O3]     ->  out-work/<board>-<opt>/ascon.out, logs/size-<board>-<opt>.txt
# The board files (clock, console, cycle counter) are the sensor-fusion benchmark's: ports/sensor-fusion-bench/boards/<board>/port.c.
# AM243x and F2800137 images run from RAM; the MSP images go into main flash. ASCON=ref (default) names the implementation folder.
# AS_PLAIN=1 (F2800137 only) leaves out the one-byte mask, to show what the unchanged code does there.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; F="$REPO/ports/sensor-fusion-bench"
B="${1:?board}"; O="${2:-O2}"; I="${ASCON:-ref}"; U="$HERE/out-work/ascon-c"; [ -d "$U" ] || bash "$HERE/fetch.sh"
TAG="$B-$O"; [ "$I" = ref ] || TAG="$TAG-$I"; [ -z "${AS_PLAIN:-}" ] || TAG="$TAG-plain"
OUT="$HERE/out-work/$TAG"; mkdir -p "$OUT/gen" "$OUT/aead" "$OUT/hash"; LOG="$OUT/build.log"; : > "$LOG"
cp "$U/crypto_aead/asconaead128/$I/"*.[ch] "$OUT/aead/"; cp "$U/crypto_hash/asconhash256/$I/"*.[ch] "$OUT/hash/"
tp() { python3 "$REPO/tools/frl/toolpath.py" "$@"; }
b() { echo "$*" >> "$LOG"; "$@" >> "$LOG" 2>&1 || { echo "FAILED: ${*: -1}"; grep -iE "error|undefined|fit" "$LOG" | head -12; exit 1; }; }
TI="-I$U/tests -I$F/src"
arm() {   # arm <compiler> <flags>: the two algorithms and the test program
  b "$1" $2 $TI -I"$OUT/aead" -c "$OUT/aead/aead.c" -o "$OUT/aead.o"; b "$1" $2 $TI -I"$OUT/hash" -c "$OUT/hash/hash.c" -o "$OUT/hash.o"
  b "$1" $2 -Wall ${AS_MAX:+-DAS_MAX=$AS_MAX} $TI -c "$HERE/src/as_main.c" -o "$OUT/as_main.o"; }
case "$B" in
host) arm cc "-$O -std=gnu11"; b cc $TI -c "$HERE/boards/host.c" -o "$OUT/host.o"; cc "$OUT"/*.o -o "$OUT/ascon"; "$OUT/ascon"; exit 0;;
mspm0g3507|mspm33c321a)
  CC="$(tp ticlang --path)"; eval "$(sed -nE 's/^(BOARD=.*|ARCH=.*|STARTUP=.*)$/\1/p' "$F/boards/$B/build.sh")"
  SDK="$(tp "$SDKKIND" --path)"; G="$OUT/gen"; C="$CC/bin/tiarmclang"; CF="$ARCH -$O -std=gnu11 -ffunction-sections -fdata-sections"
  b "$(tp sysconfig --version 1.28.0)" --compiler ticlang --product "$SDK/.metadata/product.json" --output "$G" "$F/boards/$B/$SYSCFG_FILE"
  arm "$C" "$CF"; SI="-I$G -I$SDK/source -I$SDK/source/third_party/CMSIS/Core/Include"
  b "$C" $CF "@$G/device.opt" $SI $TI -c "$F/boards/$B/port.c" -o "$OUT/port.o"
  b "$C" $CF -w "@$G/device.opt" $SI -c "$G/ti_msp_dl_config.c" -o "$OUT/cfg.o"; b "$C" $CF -w "@$G/device.opt" $SI -c "$SDK/source/$STARTUP" -o "$OUT/startup.o"
  sed -E "s/^--stack_size=[0-9]+/--stack_size=2048/" "$G/device_linker.cmd" > "$OUT/linker.cmd"
  b "$C" $ARCH -Wl,-u,_c_int00 "$OUT"/*.o -Wl,--unused_section_elimination=on -l"$G/device.cmd.genlibs" "-L$SDK/source" "$OUT/linker.cmd" -Wl,-m,"$OUT/ascon.map" -Wl,--rom_model "-L$CC/lib" -llibc.a -o "$OUT/ascon.out"
  awk '/^MEMORY CONFIGURATION/{f=1;next} /^SEGMENT ALLOCATION MAP/{f=0} f && $2 ~ /^[0-9a-f]{8}$/ && $1!="FLASH" && $1!="SRAM" && $4!="00000000"{print "OTHER REGION USED: " $0; bad=1} END{exit bad}' "$OUT/ascon.map"
  SZ="$CC/bin/tiarmsize";;
am243x)
  SDK="${SDK:-$(ls -d "$HOME"/ti/mcu_plus_sdk_am243x_12_01_00_33 /Applications/ti/mcu_plus_sdk_am243x_12_01_00_33 2>/dev/null | head -1 || true)}"
  CG="${CG:-$(ls -d /Applications/ti/ti-cgt-armllvm_release "$HOME"/ti/ti-cgt-armllvm_release 2>/dev/null | head -1 || true)}"; G="$OUT/gen"; C="$CG/bin/tiarmclang"
  b "$(dirname "$(tp sysconfig --version 1.27.0)")/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" "$SDK/examples/benchmarks/coremark_benchmark/am243x-lp/r5fss0-0_nortos/example.syscfg"
  CF="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -mthumb -$O -ffunction-sections -fdata-sections -std=gnu11 -w -DSOC_AM243X -DOS_NORTOS"
  arm "$C" "$CF"; SI="-I$CG/include/c -I$SDK/source -I$SDK/source/kernel/dpl/ -I$G"
  for s in "$F/boards/am243x/port.c" "$G"/ti_{drivers_config,drivers_open_close,board_config,board_open_close,dpl_config,pinmux_config,power_clock_config}.c; do b "$C" $CF $SI $TI -c "$s" -o "$OUT/$(basename "$s" .c).o"; done
  b "$C" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--unused_section_elimination=on -Wl,-i"$G" -Wl,-i"$SDK/source/kernel/nortos/lib" -Wl,-i"$SDK/source/drivers/lib" -Wl,-i"$SDK/source/board/lib" -Wl,-i"$CG/lib" \
    -Wl,-m="$OUT/ascon.map" -o "$OUT/ascon.out" "$OUT"/*.o -lnortos.am243x.r5f.ti-arm-clang.release.lib -ldrivers.am243x.r5f.ti-arm-clang.nortos.release.lib -lboard.am243x.r5f.ti-arm-clang.nortos.release.lib -llibc.a -llibsysbm.a "$G/linker.cmd"
  SZ="$CG/bin/tiarmsize";;
f2800137)
  C2K="$(tp c2000ware --path)"; CGT="$(tp c2000_cgt --path)"; D="$C2K/device_support/f280013x/common"; DL="$C2K/driverlib/f280013x/driverlib"
  # char is 16 bits here: the compiler has no uint8_t, and the cast in GETBYTE cuts nothing off, so the byte has to be masked
  if [ -z "${AS_PLAIN:-}" ]; then
    for w in "$OUT/aead/word.h" "$OUT/hash/word.h"; do
      sed -i.orig 's/((uint8_t)((uint64_t)(x) >> (8 \* (i))))/((uint8_t)(((uint64_t)(x) >> (8 * (i))) \& 0xff))/' "$w"
      grep -q '& 0xff))$' "$w" || { echo "word.h changed upstream: mask not applied"; exit 1; }
    done
  fi
  case "$O" in Os) OF="--opt_level=2 --opt_for_speed=0";; *) OF="--opt_level=${O#O}";; esac
  CF="-v28 -ml -mt --float_support=fpu32 --tmu_support=tmu0 --abi=eabi $OF --c11 --gcc --define=uint8_t=uint_least8_t --define=CPU1 --define=_LAUNCHXL_F2800137 --define=F280013x=1 --define=USE_PLL_SRC_XTAL --diag_suppress=10063 -I$CGT/include -I$C2K -I$D/include -I$DL $TI"
  cd "$OUT"; b "$CGT/bin/cl2000" $CF -I"$OUT/aead" -c "$OUT/aead/aead.c"; b "$CGT/bin/cl2000" $CF -I"$OUT/hash" -c "$OUT/hash/hash.c"
  for s in "$HERE/src/as_main.c" "$F/boards/f2800137/port.c" "$D/source/device.c" "$D/source/f280013x_codestartbranch.asm"; do b "$CGT/bin/cl2000" $CF -c "$s"; done
  b "$CGT/bin/cl2000" $CF -z --entry_point=code_start --stack_size=0x300 --heap_size=0 -i"$CGT/lib" --reread_libs --rom_model -m "$OUT/ascon.map" -o "$OUT/ascon.out" "$OUT"/*.obj "$F/boards/f2800137/ram_lnk.cmd" -l"$DL/ccs/Release/driverlib.lib" -llibc.a
  SZ=c28;;
*) echo "board? host mspm0g3507 mspm33c321a am243x f2800137"; exit 1;;
esac
{ echo "$TAG: code of the two Ascon objects, from the compiler's size tool (C28x: from the linker map)"; if [ "$SZ" = c28 ]; then python3 - "$OUT/ascon.map" <<'PY'
import re, sys
t = open(sys.argv[1]).read()
for o in ("aead.obj", "hash.obj"):
    w = sum(int(m[1], 16) for m in re.finditer(r"^\s+[0-9a-f]{8}\s+([0-9a-f]{8})\s+(?:\S+ : )?" + re.escape(o) + r" \(\.(?:text|const|switch)\S*\)", t, re.M))
    print(f"  {o}: {w} words = {2 * w} bytes")
PY
  else "$SZ" "$OUT/aead.o" "$OUT/hash.o" | sed "s|$OUT/||g"; fi; } | tee "$HERE/logs/size-$TAG.txt"
echo "built out-work/$TAG/ascon.out"
