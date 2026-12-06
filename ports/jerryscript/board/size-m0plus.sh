#!/bin/bash
# Stretch, build only: compile the engine and glue for a Cortex-M0+ (LP-MSPM0G3519: 512 kB flash, 128 kB RAM) and add up the object sizes.
# No link, no board layer, nothing flashed. The C library (about 20 to 30 kB) and the board layer are not in the sum.
#   PROFILE=es.next|lean HEAP_KB=64 ports/jerryscript/board/size-m0plus.sh
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; HEAP_KB="${HEAP_KB:-64}"; . "$HERE/../flags.sh"
TOOLPATHS_FAMILY=mspm0-cc; . "$REPO/tools/frl/toolpaths.sh"; CLANG="$CC/bin/tiarmclang"; SIZE="$CC/bin/tiarmsize"
OUT="$REPO/out/jerryscript/m0plus-$PROFILE"; rm -rf "$OUT"; mkdir -p "$OUT"; cd "$OUT"
export CLANG FLAGSTR="-mcpu=cortex-m0plus -mthumb -mfloat-abi=soft -Os -w -std=gnu11 -I$PORT ${JFLAGS[*]} ${JINC[*]}"
printf '%s\0' $JSRC "$PORT/engine.c" | xargs -0 -P 8 -n 1 bash -c 'f="$0"; "$CLANG" $FLAGSTR -c "$f" -o "$(basename "$f").$$.o" 2>> errors.log || echo "FAILED $f" >> errors.log'
grep -c FAILED errors.log 2>/dev/null
"$SIZE" -t *.o | tail -1 | awk -v p="$PROFILE" -v h="$HEAP_KB" '{printf "m0plus profile=%s heap_kb=%s text=%d data=%d bss=%d (objects only: add C library and board layer)\n", p, h, $1, $2, $3}'
