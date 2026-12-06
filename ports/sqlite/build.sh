#!/bin/bash
# Build SQLite 3.54.1 for the LP-AM243 (R5F core 0, bare metal, nortos) with TI Arm Clang 4.0.4 and the MCU+ SDK 12.01.00.33.
# BUILD ONLY: never touches a probe or a board.
#   ports/sqlite/build.sh       -> $OUT/sqlite.out, sqlite.map, size.txt, build.log   (OUT default ./out-sqlite)
# Env: OPT (default -Os), HEAP (bytes of SQLite heap, default 688128), ALLOC (3 = memsys3, 5 = memsys5; default 3),
#      SPEED=1 also builds SQLite's speedtest1.c into the image and adds the .speedtest command, STACK (default 65536),
#      MSRAM_LEN (hex, default 0x150000: core 0's share of OCSRAM from 0x70080000 up to the shared-memory block at 0x701D0000).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; SQ="$REPO/third-party/sqlite"
OPT="${OPT:--Os}"; HEAP="${HEAP:-688128}"; ALLOC="${ALLOC:-3}"; STACK="${STACK:-65536}"; MSRAM_LEN="${MSRAM_LEN:-0x150000}"
# Tools: SDK (or FRL_AM243_SDK), CG, SYSCFG override; otherwise found the way frl finds them (tools/frl/toolpath.py)
TP="$(cd "$(dirname "$0")/../.." && pwd)/tools/frl/toolpath.py"
SDK="${SDK:-${FRL_AM243_SDK:-}}"
if [ -z "$SDK" ]; then for r in "${FRL_TI_ROOT:-}" "$HOME/ti" /Applications/ti; do [ -n "$r" ] && [ -d "$r/mcu_plus_sdk_am243x_12_01_00_33" ] && { SDK="$r/mcu_plus_sdk_am243x_12_01_00_33"; break; }; done; fi
[ -d "$SDK" ] || { echo "MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK"; exit 2; }
CG="${CG:-$(python3 "$TP" ticlang --path --version 4.0.4)}" || exit 2
if [ -z "${SYSCFG:-}" ]; then SYSCFG_CLI="$(python3 "$TP" sysconfig --version 1.27.0)" || exit 2; SYSCFG="$(dirname "$SYSCFG_CLI")"; fi
OUT="${OUT:-$PWD/out-sqlite}"; G="$OUT/gen"; B="$OUT"; mkdir -p "$B/o"
if [ ! -f "$G/linker.cmd" ]; then
  # TI's own CoreMark example configuration: 800 MHz, UART0 console, TIMER8 clock; no sources of ours in it
  rm -rf "$G"; mkdir -p "$G"
  "$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" \
    "$SDK/examples/benchmarks/coremark_benchmark/am243x-lp/r5fss0-0_nortos/example.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -5 "$G/sysconfig.log"; exit 1; }
fi
# Linker file: core 0 gets the OCSRAM from 0x70080000 to the shared block, a big stack, a small libc heap (SQLite has its own)
sed -E "s/^ *--stack_size=[0-9]+/ --stack_size=$STACK/; s/^ *--heap_size=[0-9]+/ --heap_size=4096/; s/(MSRAM +: ORIGIN = 0x70080000 , LENGTH = )0x[0-9A-Fa-f]+/\1$MSRAM_LEN/" "$G/linker.cmd" > "$B/linker.cmd"
grep -q "LENGTH = $MSRAM_LEN" "$B/linker.cmd" || { echo "linker patch failed"; exit 1; }
CF="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -mthumb -g $OPT -ffunction-sections -fdata-sections -w"
DEF="-DSOC_AM243X -DOS_NORTOS"
SQDEF="-DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_WAL -DSQLITE_OMIT_SHARED_CACHE -DSQLITE_OMIT_LOCALTIME -DSQLITE_OMIT_AUTOINIT_NO -DSQLITE_TEMP_STORE=3 -DSQLITE_MAX_MMAP_SIZE=0 -DSQLITE_DEFAULT_MEMSTATUS=1 -DSQLITE_ENABLE_MEMSYS$ALLOC -DSQLITE_DQS=0 -DSQLITE_USE_ALLOCA=0"
INC="-I$HERE/board/include -I$CG/include/c -I$SDK/source -I$SDK/source/kernel/dpl/ -I$G -I$SQ -I$HERE/shell"
SPD=(); [ "${SPEED:-0}" = 1 ] && SPD=(-DFRL_SPEEDTEST)
[ "${SPEED:-0}" = 1 ] || SQDEF="$SQDEF -DSQLITE_OMIT_DEPRECATED"   # speedtest1.c calls the deprecated sqlite3_trace
cd "$B"; : > build.log; ok=1; OBJS=""
cc1() { o="$1"; shift; OBJS="$OBJS o/$o.obj"; echo "tiarmclang $*" >> build.log; "$CG/bin/tiarmclang" -c $CF $DEF $INC "$@" -o "o/$o.obj" >> build.log 2>&1 || ok=0; }
for f in ti_drivers_config ti_drivers_open_close ti_board_config ti_board_open_close ti_dpl_config ti_pinmux_config ti_power_clock_config; do cc1 $f "$G/$f.c"; done
cc1 main "$HERE/board/main.c" ${SPD[@]+"${SPD[@]}"} -DFRL_HEAP_BYTES=$HEAP
cc1 sqlite_vfs "$HERE/board/sqlite_vfs.c"
cc1 sqlshell "$HERE/shell/sqlshell.c"
cc1 sqlite3 "$SQ/sqlite3.c" $SQDEF
[ "${SPEED:-0}" = 1 ] && cc1 speedtest1 "$SQ/test/speedtest1.c" -Dmain=speedtest1_main -DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0
[ "${SPEED:-0}" = 1 ] && cc1 frl_io "$HERE/board/frl_io.c"
if [ $ok = 1 ]; then
  LP="-Wl,-i$G -Wl,-i$SDK/source/kernel/nortos/lib -Wl,-i$SDK/source/drivers/lib -Wl,-i$SDK/source/board/lib -Wl,-i$SDK/source/mathlib/lib -Wl,-i$CG/lib"
  LIBS="-lnortos.am243x.r5f.ti-arm-clang.release.lib -ldrivers.am243x.r5f.ti-arm-clang.nortos.release.lib -lmathlib.am243x.r5f.ti-arm-clang.nortos.release.lib -lboard.am243x.r5f.ti-arm-clang.nortos.release.lib -llibc.a -llibsysbm.a"
  "$CG/bin/tiarmclang" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--use_memset=fast -Wl,--use_memcpy=fast -Wl,--unused_section_elimination=on \
    $LP -Wl,-m="$B/sqlite.map" -o "$B/sqlite.out" $OBJS $LIBS "$B/linker.cmd" >> build.log 2>&1 || ok=0
fi
if [ $ok = 0 ]; then echo "BUILD FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -20; exit 1; fi
echo "am243x sqlite opt=$OPT alloc=memsys$ALLOC heap=$HEAP stack=$STACK speed=${SPEED:-0}" > size.txt
"$CG/bin/tiarmsize" -A sqlite.out | grep -E "^\.(text|rodata|data|bss|sysmem|stack) " >> size.txt
cat size.txt; echo "built $B/sqlite.out"
