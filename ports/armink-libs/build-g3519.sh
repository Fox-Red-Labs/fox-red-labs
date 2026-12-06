#!/bin/bash
# FlashDB, CmBacktrace and letter-shell on the LP-MSPM0G3519, no radio, no RTOS. BUILD ONLY: never touches a probe or a board.
#   bash build-g3519.sh [GRAN] [CACHE] [SEC]    GRAN = FlashDB write granularity in bits (default 64: the flash keeps an ECC code per 64-bit word);
#                                               CACHE = key cache entries (default 512), SEC = sector cache entries (default 32)
# Output: out/g3519-g<GRAN>-c<CACHE>-s<SEC>/armink.out with armink.map and size.txt. Upstream comes from third-party/{flashdb,cmbacktrace,letter-shell}, unmodified.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
. "$REPO/tools/frl/toolpaths.sh"
GRAN="${1:-64}"; CACHE="${2:-512}"; SEC="${3:-32}"; OPT="${OPT:--Os}"
FDB="$REPO/third-party/flashdb"; CMB="$REPO/third-party/cmbacktrace/cm_backtrace"; SH="$REPO/third-party/letter-shell/src"
B="$HERE/board/lp-mspm0g3519"; O="$HERE/out/g3519-g$GRAN-c$CACHE-s$SEC"; rm -rf "$O"; mkdir -p "$O/obj"; cd "$O"
CLANG="$CC/bin/tiarmclang"
CF="$OPT -g -gdwarf-3 -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb -ffunction-sections -fdata-sections -Wall -Wno-unused-function"
CF="$CF -D__MSPM0G3519__ -DARMINK_G3519 -I$B -I$HERE/board -I$HERE/app -I$FDB/inc -I$FDB/port/fal/inc -I$CMB -I$SH -I$SDK/source -I$SDK/source/third_party/CMSIS/Core/Include"
CF="$CF -DFDB_WRITE_GRAN=$GRAN -DFDB_KV_CACHE_TABLE_SIZE=$CACHE -DFDB_SECTOR_CACHE_TABLE_SIZE=$SEC -include stddef.h -DCMB_USER_CFG '-DSHELL_CFG_USER=\"shell_user_cfg.h\"'"
src=( "$HERE/app/main.c" "$B/hal.c" "$B/fal_port.c" "$B/fault.c" "$SDK/source/ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g351x_ticlang.c"
      "$FDB/src/fdb.c" "$FDB/src/fdb_kvdb.c" "$FDB/src/fdb_tsdb.c" "$FDB/src/fdb_utils.c"
      "$FDB/port/fal/src/fal.c" "$FDB/port/fal/src/fal_flash.c" "$FDB/port/fal/src/fal_partition.c"
      "$CMB/cm_backtrace.c" "$SH/shell.c" "$SH/shell_ext.c" )
objs=(); : > compile.log
for f in "${src[@]}"; do o="obj/$(basename "${f%.c}").o"; eval "$CLANG $CF -c '$f' -o $o" 2>>compile.log || { tail -30 compile.log; exit 1; }; objs+=("$o"); done
"$CLANG" -mcpu=cortex-m0plus -march=thumbv6m -mfloat-abi=soft -mthumb "${objs[@]}" -o armink.out -Wl,-uinterruptVectors \
  "$B/armink_g3519.cmd" -Wl,-m,armink.map -Wl,--rom_model -Wl,--warn_sections -L"$CC/lib" -llibc.a "$SDK/source/ti/driverlib/lib/ticlang/m0p/mspm0gx51x/driverlib.a" > link.log 2>&1 || { tail -30 link.log; exit 1; }
grep -E '^ +(BCR|BSL)_CONFIG ' armink.map | awk '$4!="00000000"{print "NONMAIN USED"; exit 1}' || exit 1
"$CC/bin/tiarmsize" armink.out | tee size.txt
"$CC/bin/tiarmsize" obj/*.o > objsizes.txt
echo "built $O/armink.out"
