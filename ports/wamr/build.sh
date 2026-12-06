#!/bin/bash
# Build WAMR 2.4.6 (WebAssembly Micro Runtime) for the LP-AM243 (R5F core 0, bare metal, nortos) with TI Arm Clang 4.0.4 and the MCU+ SDK 12.01.00.33.
# BUILD ONLY: never touches a probe or a board.
#   INTERP=classic ports/wamr/build.sh    -> $OUT/wamr.out, wamr.map, size.txt, build.log   (OUT default ./out-wamr-$INTERP)
#   INTERP=fast    ports/wamr/build.sh    the fast interpreter (WASM_ENABLE_FAST_INTERP=1)
# Env: OPT (default -Os), POOL (bytes of WAMR heap pool, default 655360), WSTACK (wasm stack bytes per instance, default 32768),
#      STACK (C stack bytes, default 131072), MSRAM_LEN (hex, default 0x150000: core 0's share of OCSRAM), MINI=1 (mini loader), CG, SYSCFG.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; W="$REPO/third-party/wamr/core"
INTERP="${INTERP:-classic}"; OPT="${OPT:--Os}"; POOL="${POOL:-655360}"; WSTACK="${WSTACK:-32768}"; STACK="${STACK:-131072}"; MSRAM_LEN="${MSRAM_LEN:-0x150000}"
case "$INTERP" in classic) FAST=0;; fast) FAST=1;; *) echo "INTERP must be classic or fast"; exit 1;; esac
# Tools: SDK (or FRL_AM243_SDK), CG, SYSCFG override; otherwise found the way frl finds them (tools/frl/toolpath.py)
TP="$(cd "$(dirname "$0")/../.." && pwd)/tools/frl/toolpath.py"
SDK="${SDK:-${FRL_AM243_SDK:-}}"
if [ -z "$SDK" ]; then for r in "${FRL_TI_ROOT:-}" "$HOME/ti" /Applications/ti; do [ -n "$r" ] && [ -d "$r/mcu_plus_sdk_am243x_12_01_00_33" ] && { SDK="$r/mcu_plus_sdk_am243x_12_01_00_33"; break; }; done; fi
[ -d "$SDK" ] || { echo "MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK"; exit 2; }
CG="${CG:-$(python3 "$TP" ticlang --path --version 4.0.4)}" || exit 2
if [ -z "${SYSCFG:-}" ]; then SYSCFG_CLI="$(python3 "$TP" sysconfig --version 1.27.0)" || exit 2; SYSCFG="$(dirname "$SYSCFG_CLI")"; fi
OUT="${OUT:-$PWD/out-wamr-$INTERP}"; G="$OUT/gen"; B="$OUT"; mkdir -p "$B/o"
if [ ! -f "$G/linker.cmd" ]; then
  # TI's own CoreMark example configuration: 800 MHz, UART0 console, TIMER8 clock; no sources of ours in it
  rm -rf "$G"; mkdir -p "$G"
  "$SYSCFG/sysconfig_cli.sh" --product "$SDK/.metadata/product.json" --context r5fss0-0 --part ALX --package ALX --output "$G" \
    "$SDK/examples/benchmarks/coremark_benchmark/am243x-lp/r5fss0-0_nortos/example.syscfg" > "$G/sysconfig.log" 2>&1 || { echo "SYSCONFIG FAILED"; tail -5 "$G/sysconfig.log"; exit 1; }
fi
# Linker file: core 0 gets the OCSRAM from 0x70080000 to the shared block, a big C stack, a small libc heap (WAMR has its own pool)
sed -E "s/^ *--stack_size=[0-9]+/ --stack_size=$STACK/; s/^ *--heap_size=[0-9]+/ --heap_size=4096/; s/(MSRAM +: ORIGIN = 0x70080000 , LENGTH = )0x[0-9A-Fa-f]+/\1$MSRAM_LEN/" "$G/linker.cmd" > "$B/linker.cmd"
grep -q "LENGTH = $MSRAM_LEN" "$B/linker.cmd" || { echo "linker patch failed"; exit 1; }
CF="-mcpu=cortex-r5 -mfloat-abi=hard -mfpu=vfpv3-d16 -mthumb -g $OPT -ffunction-sections -fdata-sections -w"
DEF="-DSOC_AM243X -DOS_NORTOS"
# WAMR configuration (the same switches build-scripts/config_common.cmake sets): interpreter only, libc-builtin only, no WASI, no threads, no AOT,
# software bounds checks (no MMU), the runtime allocates from the pool it is given
WDEF="-DBUILD_TARGET_THUMB -DBH_MALLOC=wasm_runtime_malloc -DBH_FREE=wasm_runtime_free -DWASM_ENABLE_INTERP=1 -DWASM_ENABLE_FAST_INTERP=$FAST \
 -DWASM_ENABLE_AOT=0 -DWASM_ENABLE_JIT=0 -DWASM_ENABLE_LIBC_BUILTIN=1 -DWASM_ENABLE_LIBC_WASI=0 -DWASM_ENABLE_MINI_LOADER=${MINI:-0} \
 -DWASM_ENABLE_BULK_MEMORY=0 -DWASM_ENABLE_SHARED_MEMORY=0 -DWASM_ENABLE_MULTI_MODULE=0 -DWASM_ENABLE_THREAD_MGR=0 -DWASM_ENABLE_LIB_PTHREAD=0 \
 -DWASM_ENABLE_SIMD=0 -DWASM_ENABLE_GLOBAL_HEAP_POOL=0 -DWASM_DISABLE_HW_BOUND_CHECK=1 -DWASM_DISABLE_STACK_HW_BOUND_CHECK=1 -DWASM_DISABLE_WAKEUP_BLOCKING_OP=1"
INC="-I$HERE/board/platform -I$W/shared/platform/include -I$W/shared/utils -I$W/shared/mem-alloc -I$W/shared/mem-alloc/ems -I$W/iwasm/include -I$W/iwasm/common -I$W/iwasm/interpreter -I$W/iwasm/libraries/libc-builtin -I$W -I$CG/include/c -I$SDK/source -I$SDK/source/kernel/dpl/ -I$G"
cd "$B"; : > build.log; rm -rf jobs; mkdir jobs; OBJS=""; NJ=0
cc1() { o="$1"; shift; OBJS="$OBJS o/$o.obj"; echo "\"$CG/bin/tiarmclang\" -c $CF $DEF $INC $* -o o/$o.obj > o/$o.log 2>&1 || echo FAIL $o >> fails.txt" > jobs/$NJ.sh; NJ=$((NJ+1)); }
rm -f fails.txt o/*.log
for f in ti_drivers_config ti_drivers_open_close ti_board_config ti_board_open_close ti_dpl_config ti_pinmux_config ti_power_clock_config; do cc1 $f "$G/$f.c"; done
cc1 main "$HERE/board/main.c" -DFRL_POOL_BYTES=$POOL -DFRL_WASM_STACK=$WSTACK -DFRL_INTERP_NAME=\\\"$INTERP\\\"
cc1 native "$HERE/board/native.c"
cc1 frl_platform "$HERE/board/platform/frl_platform.c" $WDEF
for f in $W/shared/utils/*.c $W/shared/mem-alloc/mem_alloc.c $W/shared/mem-alloc/ems/*.c $W/iwasm/common/*.c $W/iwasm/common/arch/invokeNative_general.c \
         $W/iwasm/interpreter/wasm_runtime.c $W/iwasm/libraries/libc-builtin/libc_builtin_wrapper.c; do
  case "$f" in */wasm_application.c) continue;; esac
  cc1 "$(basename "$(dirname "$f")")_$(basename "$f" .c)" "$f" $WDEF
done
[ "${MINI:-0}" = 1 ] && LD=wasm_mini_loader.c || LD=wasm_loader.c
[ "$FAST" = 1 ] && IN=wasm_interp_fast.c || IN=wasm_interp_classic.c
cc1 loader "$W/iwasm/interpreter/$LD" $WDEF
cc1 interp "$W/iwasm/interpreter/$IN" $WDEF
ls jobs/*.sh | xargs -P 8 -n 1 bash
cat o/*.log > build.log 2>/dev/null
if [ -s fails.txt ]; then echo "BUILD FAILED"; cat fails.txt; grep -hE "error" o/*.log | head -20; exit 1; fi
LP="-Wl,-i$G -Wl,-i$SDK/source/kernel/nortos/lib -Wl,-i$SDK/source/drivers/lib -Wl,-i$SDK/source/board/lib -Wl,-i$SDK/source/mathlib/lib -Wl,-i$CG/lib"
LIBS="-lnortos.am243x.r5f.ti-arm-clang.release.lib -ldrivers.am243x.r5f.ti-arm-clang.nortos.release.lib -lmathlib.am243x.r5f.ti-arm-clang.nortos.release.lib -lboard.am243x.r5f.ti-arm-clang.nortos.release.lib -llibc.a -llibsysbm.a"
"$CG/bin/tiarmclang" -Wl,--diag_suppress=10063 -Wl,--ram_model -Wl,--reread_libs -Wl,--zero_init=on -Wl,--use_memset=fast -Wl,--use_memcpy=fast -Wl,--unused_section_elimination=on \
  $LP -Wl,-m="$B/wamr.map" -o "$B/wamr.out" $OBJS $LIBS "$B/linker.cmd" >> build.log 2>&1 || { echo "LINK FAILED"; grep -iE "error|undefined|overflow|does not fit" build.log | head -30; exit 1; }
echo "am243x wamr interp=$INTERP opt=$OPT pool=$POOL wasm_stack=$WSTACK c_stack=$STACK mini_loader=${MINI:-0}" > size.txt
"$CG/bin/tiarmsize" -A wamr.out >> size.txt   # every section: the image load size and RAM figures add up from these, boot sections included
cat size.txt; echo "built $B/wamr.out"
