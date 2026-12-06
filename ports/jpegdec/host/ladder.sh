#!/bin/bash
# Size ladder: builds the board image with smaller values of the library's own buffer macros, runs the exact-match check against a Mac build with the same macros, and
# writes one line per step: the map's sizes, the decoder's state size on the board, the result.
#   host/ladder.sh <scratch dir> <log file>       (run under: python3 tools/frl/lock.py exec --serial <probe serial> --)
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"; S="$1"; L="$2"; : > "$L"
echo "# size ladder: MAX_BUFFERED_PIXELS (px), JPEG_FILE_BUF_SIZE (file), FILE_HIGHWATER (hw); sizes from the linker map; pass = every decode equal to a Mac build with the same macros" >> "$L"
step() {  # name px file hw
  local n="$1"; export PIXBUF="$2" FILEBUF="$3" FILEHW="$4"
  mkdir -p "$S/$n"
  ( cd "$S/$n" && OUT="$S/$n/b" "$HERE/build.sh" > build.out 2>&1 ); local line; line="$(grep '^mspm0l2228' "$S/$n/build.out" || echo "BUILD FAILED: $(tail -1 "$S/$n/build.out")")"
  if [ -f "$S/$n/b/jpegdec.out" ]; then
    OUT="$S/$n/m" "$HERE/host/build_mac.sh" > "$S/$n/mac.out" 2>&1
    python3 "$HERE/host/jpegdec_host.py" run "$S/$n/b/jpegdec.out" "$S/$n/m/jd_host_board" "$S/$n/run" --quick > "$S/$n/run.txt" 2>&1
    local res; res="$(grep RESULT "$S/$n/run.txt" || echo "RESULT none ($(tail -1 "$S/$n/run.txt"))")"; local st; st="$(python3 -c "import json;print(json.load(open('$S/$n/run-summary.json'))['state_bytes'])" 2>/dev/null || echo '?')"
    local fails; fails="$(grep -c '^FAIL' "$S/$n/run.txt")"
    echo "$n: $line state_bytes=$st $res fails=$fails" >> "$L"
    grep '^FAIL' "$S/$n/run.txt" | head -4 | sed 's/^/    /' >> "$L"
  else echo "$n: $line" >> "$L"; fi
}
step default  2048 2048 1536
step px1024   1024 2048 1536
step px512     512 2048 1536
step file1024 2048 1024 768
step file512  2048  512 256
step small     512 1024 768
