#!/bin/bash
# Build the meter for an LP-MSPM0 board against the stm32hal_on_mspm0 layer (ST's names on MSPM0 DriverLib).
#   BOARD=mspm0g3507|mspm0g5187 ./build_mspm0.sh [capture-seconds]      output: out/<board>/dlms_<board>.out
# The stack is fetched by fetch.sh (GPL-2.0, never copied here). The object types the meter does not use are cut out with the stack's
# own DLMS_IGNORE_* switches, which are -D flags, so no stack file is edited.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
BOARD="${BOARD:-mspm0g3507}"; CAP="${1:-900}"
# DEMO=1 builds the demo-keys image (public DLMS test values, for the Gurux client test); the default is the provisioned-keys image.
DEMO_FLAG=""; SUF=""; [ -n "${DEMO:-}" ] && { DEMO_FLAG="-DMETER_DEMO_KEYS"; SUF="_demo"; }
case "$BOARD" in mspm0g3507) SC="$HERE/board/dlms-g3507.syscfg";; mspm0g5187) SC="$HERE/board/dlms-g5187.syscfg";;
  mspm0l2228) SC="${L2228_SYSCFG:?set L2228_SYSCFG to boards/mspm0l2228/selftest.syscfg of a layer that has it (not on main at the time of writing)}"; STORE="-DMETER_STORE_BASE=0x3F000u -DMETER_KEYS_BASE=0x3EC00u";; *) echo "BOARD $BOARD: add its syscfg and flash base"; exit 1;; esac
G="$("$HERE/fetch.sh" 2>/dev/null)"
. "$HERE/stack_config.sh"
SRCS=()
for f in "$G"/development/src/*.c; do case "$f" in */gxsetignoremalloc.c) ;; *) SRCS+=("$f");; esac; done
SRCS+=("$HERE/src/meter_app.c" "$HERE/src/meter_store.c" "$HERE/src/meter_heap.c" "$HERE/board/main.c" "$HERE/board/utc_mktime.c")
mkdir -p "$HERE/out"
OUT="$HERE/out" "${LAYER_BUILD:-$REPO/portability/shim/stm32hal_on_mspm0/build.sh}" "dlms_$BOARD$SUF" "$SC" "${SRCS[@]}" -DUSE_HAL_DRIVER -DGX_DLMS_MICROCONTROLLER $IGN \
  $DEMO_FLAG -DMETER_DEFAULT_CAPTURE_S=${CAP}u -DMETER_HEAP_BYTES=3072u ${STORE:-} "-include $HERE/src/meter_heap.h" "-I$G/development/include" "-I$HERE/src" -Os 2>&1 | tail -6
# the store is the last 4 kB of a 128 kB part: the image must end below the key page at 0x1EC00
CC="$(python3 "$REPO/tools/frl/toolpath.py" ticlang --path)"
"$CC/bin/tiarmreadelf" -l "$HERE/out/dlms_$BOARD$SUF/dlms_$BOARD$SUF.out" | python3 -c "
import sys,re
end=0
for l in sys.stdin:
    m=re.match(r'\s+LOAD\s+0x\w+\s+0x(\w+)\s+0x(\w+)\s+0x(\w+)',l)
    if m and int(m.group(2),16)<0x20000000: end=max(end,int(m.group(2),16)+int(m.group(3),16))
print('flash image ends at 0x%X; key page starts at 0x1EC00: %s' % (end, 'ok' if end<=0x1EC00 else 'OVERLAP'))
"
