#!/bin/bash
# Native build of the meter for the Mac (or Linux). Output: out/host/meter_host
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
G="$("$HERE/fetch.sh" 2>/dev/null)"
OUT="$HERE/out/host"; mkdir -p "$OUT"
. "$HERE/stack_config.sh"
SRCS=("$G"/development/src/*.c "$HERE"/src/meter_app.c "$HERE"/src/meter_heap.c "$HERE"/src/meter_store.c "$HERE"/host/st_hal_host.c "$HERE"/host/main_host.c)
# the stack's setmalloc/setignoremalloc variants are two ways to build the same file: take the default one
FILTER=()
for f in "${SRCS[@]}"; do case "$f" in */gxsetignoremalloc.c) ;; *) FILTER+=("$f");; esac; done
cc -std=gnu99 -O2 -Wall -Wno-unused-function -DMETER_HOST -DMETER_HEAP_BYTES=${METER_HEAP_BYTES:-3072} -include "$HERE/src/meter_heap.h" $IGN $METER_CFLAGS -DGX_DLMS_MICROCONTROLLER -DMETER_DEFAULT_CAPTURE_S=900u \
   -I"$G/development/include" -I"$HERE/src" -I"$HERE/host" "${FILTER[@]}" -lm -o "$OUT/meter_host" 2> "$OUT/build.log" || { grep -m10 -E "error|undefined" "$OUT/build.log"; exit 1; }
cc -std=gnu99 -O2 -Wall -Wno-unused-function -DMETER_HOST -DMETER_DEMO_KEYS -DMETER_HEAP_BYTES=${METER_HEAP_BYTES:-3072} -include "$HERE/src/meter_heap.h" $IGN $METER_CFLAGS -DGX_DLMS_MICROCONTROLLER -DMETER_DEFAULT_CAPTURE_S=900u \
   -I"$G/development/include" -I"$HERE/src" -I"$HERE/host" "${FILTER[@]}" -lm -o "$OUT/meter_host_demo" 2> "$OUT/build-demo.log" || { grep -m10 -E "error|undefined" "$OUT/build-demo.log"; exit 1; }
echo "built $OUT/meter_host (provisioned keys) and meter_host_demo (public demo keys)"
cc -std=gnu99 -O1 -Wall -DMETER_HOST -I"$HERE/src" -I"$HERE/host" "$HERE/host/test_store.c" "$HERE/src/meter_store.c" "$HERE/host/st_hal_host.c" -o "$OUT/test_store"
echo "built $OUT/test_store"
