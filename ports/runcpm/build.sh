#!/bin/bash
# Build RunCPM (third-party/runcpm) for the LP-AM243 (R5F core 0, bare metal, nortos) with TI Arm Clang 4.0.4 and the MCU+ SDK 12.01.00.33.
# BUILD ONLY: never touches a probe or a board.
#   ports/runcpm/build.sh       -> $OUT/runcpm.out, runcpm.map, size.txt, build.log   (OUT default ./out-runcpm)
# Env: OPT (default -O2), CPU (cpu1.h default; cpu2.h, cpu4.h are upstream's other Z80 cores), MSRAM_LEN (hex, default 0x150000),
#      STACK (default 16384), NOEXZ=1 leaves ZEXALL out of the image.
# It fetches ZEXDOC.COM and ZEXALL.COM (GPL, not kept in the repository) with host/fetch_programs.sh and assembles the port's own
# CP/M programs from board/disk/*.ASM with host/z80asm.py.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; RC="$REPO/third-party/runcpm"
OPT="${OPT:--O2}"; CPU="${CPU:-cpu1.h}"; STACK="${STACK:-16384}"; MSRAM_LEN="${MSRAM_LEN:-0x150000}"
# Tools: SDK (or FRL_AM243_SDK), CG, SYSCFG override; otherwise found the way frl finds them (tools/frl/toolpath.py)
TP="$(cd "$(dirname "$0")/../.." && pwd)/tools/frl/toolpath.py"
SDK="${SDK:-${FRL_AM243_SDK:-}}"
if [ -z "$SDK" ]; then for r in "${FRL_TI_ROOT:-}" "$HOME/ti" /Applications/ti; do [ -n "$r" ] && [ -d "$r/mcu_plus_sdk_am243x_12_01_00_33" ] && { SDK="$r/mcu_plus_sdk_am243x_12_01_00_33"; break; }; done; fi
[ -d "$SDK" ] || { echo "MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK"; exit 2; }
CG="${CG:-$(python3 "$TP" ticlang --path --version 4.0.4)}" || exit 2
if [ -z "${SYSCFG:-}" ]; then SYSCFG_CLI="$(python3 "$TP" sysconfig --version 1.27.0)" || exit 2; SYSCFG="$(dirname "$SYSCFG_CLI")"; fi
OUT="${OUT:-$PWD/out-runcpm}"; G="$OUT/gen"; B="$OUT"; mkdir -p "$B/o" "$B/disk"
DEST="$OUT/fetched" "$HERE/host/fetch_programs.sh" > "$B/fetched.sha256" || { echo "FETCH FAILED"; exit 1; }
for p in UPTIME PUTF PATN; do python3 "$HERE/host/z80asm.py" "$HERE/board/disk/$p.ASM" "$B/disk/$p.COM" || { echo "ASSEMBLE FAILED $p"; exit 1; }; done
printf 'Hello from the RAM disk.\r\nSecond line.\r\n' > "$B/disk/HELLO.TXT"
FILES=("$B/disk/HELLO.TXT=A/0/HELLO.TXT" "$B/disk/UPTIME.COM=A/0/UPTIME.COM" "$B/disk/PUTF.COM=A/0/PUTF.COM" "$B/disk/PATN.COM=A/0/PATN.COM" "$B/fetched/ZEXDOC.COM=A/0/ZEXDOC.COM")
[ "${NOEXZ:-0}" = 1 ] || FILES+=("$B/fetched/ZEXALL.COM=A/0/ZEXALL.COM")
python3 "$HERE/host/mkdisk.py" "$B/disk_files.c" "${FILES[@]}"
if [ ! -f "$G/linker.cmd" ]; then
  # TI's own CoreMark example configuration: 800 MHz clock, UART0 console, TIMER8 tick; no sources of ours in it
  rm -rf "$G"; mkdir -p "$G"
  "$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" \
    "$SDK/examples/benchmarks/coremark_benchmark/am243x-lp/r5fss0-0_nortos/example.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -5 "$G/sysconfig.log"; exit 1; }
fi
sed -E "s/^ *--stack_size=[0-9]+/ --stack_size=$STACK/; s/^ *--heap_size=[0-9]+/ --heap_size=8192/; s/(MSRAM +: ORIGIN = 0x70080000 , LENGTH = )0x[0-9A-Fa-f]+/\1$MSRAM_LEN/" "$G/linker.cmd" > "$B/linker.cmd"
grep -q "LENGTH = $MSRAM_LEN" "$B/linker.cmd" || { echo "linker patch failed"; exit 1; }
CF="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -mthumb -g $OPT -ffunction-sections -fdata-sections -w"
DEF="-DSOC_AM243X -DOS_NORTOS"
INC="-I$CG/include/c -I$SDK/source -I$SDK/source/kernel/dpl/ -I$G"
cd "$B"; : > build.log; ok=1; OBJS=""
cc1() { o="$1"; shift; OBJS="$OBJS o/$o.obj"; echo "tiarmclang $*" >> build.log; "$CG/bin/tiarmclang" -c $CF $DEF "$@" -o "o/$o.obj" >> build.log 2>&1 || ok=0; }
for f in ti_drivers_config ti_drivers_open_close ti_board_config ti_board_open_close ti_dpl_config ti_pinmux_config ti_power_clock_config; do cc1 $f $INC "$G/$f.c"; done
cc1 main $INC "$HERE/board/main.c"
cc1 disk_files "$B/disk_files.c"
# upstream's main.c as shipped: its main() is renamed, the board's abstraction file is read first (its include guard replaces abstraction_posix.h)
cc1 runcpm $INC -I"$RC/RunCPM" -I"$HERE/board" -include "$HERE/board/abstraction_am243.h" -Dmain=runcpm_main -DCCP_INTERNAL "-DCPU=\"$CPU\"" "$RC/RunCPM/main.c"
if [ $ok = 1 ]; then
  LP="-Wl,-i$G -Wl,-i$SDK/source/kernel/nortos/lib -Wl,-i$SDK/source/drivers/lib -Wl,-i$SDK/source/board/lib -Wl,-i$SDK/source/mathlib/lib -Wl,-i$CG/lib"
  LIBS="-lnortos.am243x.r5f.ti-arm-clang.release.lib -ldrivers.am243x.r5f.ti-arm-clang.nortos.release.lib -lmathlib.am243x.r5f.ti-arm-clang.nortos.release.lib -lboard.am243x.r5f.ti-arm-clang.nortos.release.lib -llibc.a -llibsysbm.a"
  "$CG/bin/tiarmclang" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--use_memset=fast -Wl,--use_memcpy=fast -Wl,--unused_section_elimination=on \
    $LP -Wl,-m="$B/runcpm.map" -o "$B/runcpm.out" $OBJS $LIBS "$B/linker.cmd" >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
echo "am243x runcpm opt=$OPT cpu=$CPU stack=$STACK" > size.txt
"$CG/bin/tiarmsize" -A runcpm.out | grep -E "^\.(text|rodata|data|bss|sysmem|stack) " >> size.txt
cat size.txt; echo "built $B/runcpm.out"
