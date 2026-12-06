#!/bin/bash
# One command: bash build.sh [GRAN] [CACHE]   GRAN = flash write granularity in bits for FlashDB: 8 (default), 32 or 64;
#                                              CACHE = FDB_KV_CACHE_TABLE_SIZE, the key cache entries (default 64, the library default)
#                                              SEC   = FDB_SECTOR_CACHE_TABLE_SIZE, the sector cache entries (default 8, the library default)
# Builds out/armink-g<GRAN>-c<CACHE>-s<SEC>/armink.out and .hex with TI Arm Clang and the SimpleLink Low Power F3 SDK, no radio, no RTOS.
# The three libraries come from third-party/{flashdb,cmbacktrace,letter-shell}, unmodified. Tools are found the way frl finds them.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; TP="python3 $REPO/tools/frl/toolpath.py"
GRAN="${1:-8}"; CACHE="${2:-64}"; SEC="${3:-8}"; OPT="${OPT:--Os}"
SDK="${SDK:-$($TP f3_sdk --path)}"
SYSCFG="${SYSCFG:-$($TP sysconfig --version 1.28.0)}"
TC="${TC:-$($TP ticlang --version 5.1.1.LTS --path)}"
FDB="$REPO/third-party/flashdb"; CMB="$REPO/third-party/cmbacktrace/cm_backtrace"; SH="$REPO/third-party/letter-shell/src"
O="$HERE/out/armink-g$GRAN-c$CACHE-s$SEC"; mkdir -p "$O/obj"; cd "$O"
CC="$TC/bin/tiarmclang"
echo "== sysconfig"; "$SYSCFG" --compiler ticlang --product "$SDK/.metadata/product.json" --output . "$HERE/board/armink.syscfg" > syscfg.log 2>&1 || { tail -20 syscfg.log; exit 1; }
CF="$OPT -g -gdwarf-3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -ffunction-sections -fdata-sections -Wall -Wno-unused-function"
CF="$CF @ti_utils_build_compiler.opt -I. -I$HERE/board -I$HERE/app -I$FDB/inc -I$FDB/port/fal/inc -I$CMB -I$SH"
CF="$CF -I$SDK/source -I$SDK/kernel/nortos -I$SDK/kernel/nortos/posix -DFDB_WRITE_GRAN=$GRAN -DFDB_KV_CACHE_TABLE_SIZE=$CACHE -DFDB_SECTOR_CACHE_TABLE_SIZE=$SEC -include stddef.h -DCMB_USER_CFG '-DSHELL_CFG_USER=\"shell_user_cfg.h\"'"
src=( "$HERE/app/main.c" "$HERE/board/hal.c" "$HERE/board/fal_port.c" "$HERE/board/startup.c" ti_drivers_config.c ti_devices_config.c
      "$FDB/src/fdb.c" "$FDB/src/fdb_kvdb.c" "$FDB/src/fdb_tsdb.c" "$FDB/src/fdb_utils.c"
      "$FDB/port/fal/src/fal.c" "$FDB/port/fal/src/fal_flash.c" "$FDB/port/fal/src/fal_partition.c"
      "$CMB/cm_backtrace.c" "$SH/shell.c" "$SH/shell_ext.c" )
objs=()
echo "== compile"
for f in "${src[@]}"; do o="obj/$(basename "${f%.c}").o"; eval "$CC $CF -c '$f' -o $o" 2>>compile.log || { tail -30 compile.log; exit 1; }; objs+=("$o"); done
echo "== link"
$CC -Wl,-u,_c_int00 "${objs[@]}" -L"$SDK/source" -L"$SDK/kernel/nortos" -Wl,--search_path=. ti_utils_build_linker.cmd.genlibs "$HERE/board/lpf3_armink.cmd" \
  -Wl,-m,armink.map -Wl,--rom_model -Wl,--warn_sections -L"$TC/lib" -llibc.a -o armink.out > link.log 2>&1 || { tail -30 link.log; exit 1; }
"$SDK/tools/common/crc_tool/crc_tool" patch-image --elf ./armink.out --symbol-prefix ti_utils_build_GenMap_sym_CRC --output ./armink.out >> link.log 2>&1
"$TC/bin/tiarmobjcopy" -O ihex armink.out armink.hex
echo "== size (whole image)"; "$TC/bin/tiarmsize" armink.out | tee size.txt
for p in allowDebugPort allowChipErase allowFlashProgram allowReturnToFactory; do
  grep -qE "\.$p[[:space:]]*=[[:space:]]*CCFG_PERMISSION_ALLOW" ti_devices_config.c || { echo "CCFG: $p is not ALLOW. Not flashing."; exit 4; }
done; echo "CCFG OK: debug port, chip erase, flash program and return to factory all allowed."
echo "== per-object sizes (text data bss)"; "$TC/bin/tiarmsize" obj/*.o | tee objsizes.txt
