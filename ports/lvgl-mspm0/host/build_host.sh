#!/bin/bash
# Build the Mac reference renderer: LVGL from third-party/lvgl with ports/lvgl-mspm0/board/lv_conf.h. Output in ports/lvgl-mspm0/out/host/.
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"; LVGL="$HERE/../../third-party/lvgl"; OUT="$HERE/out/host"; mkdir -p "$OUT"
F="-O1 -DLV_CONF_INCLUDE_SIMPLE -DLV_MEM_SIZE=24576 -DDRAW_ROWS=20 -I$HERE/board -I$LVGL -w"
( cd "$LVGL/src"; find . -name '*.c' -not -path './drivers/*' -not -path './libs/*' | sort ) > "$OUT/files.txt"
one() { f="$1"; o="$OUT/$(echo "${f#./}" | tr '/' '_' | sed 's/\.c$/.o/')"; [ -f "$o" ] || cc $F -c "$LVGL/src/${f#./}" -o "$o"; }
export -f one; export F LVGL OUT
xargs -P 6 -I{} bash -c 'one {}' < "$OUT/files.txt"
cc $F "$HERE/host/host_render.c" "$HERE/board/scene.c" "$OUT"/*.o -o "$OUT/host_render"
echo "built $OUT/host_render"
