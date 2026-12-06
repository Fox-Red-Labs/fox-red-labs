#!/bin/bash
# Build FastLED for the Mac (its stub platform: no pins, no timing) and the harness. Writes $OUT/host/harness.
# The FastLED tree is the staged one (build.sh stage), so the host build runs the same sources, patch and mspm0_pack.h.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; PORT="$(cd "$HERE/.." && pwd)"
OUT="${OUT:-$PWD/out-fastled}"; S="$OUT/user/libraries/FastLED/src"; H="$OUT/host"; mkdir -p "$H/obj" "$H/shadow/platforms/shared/mock/esp/32/drivers"
[ -d "$S" ] || "$PORT/build.sh" stage
# One upstream line does not compile on the stub platform without ARDUINO (stub::fl::micros): a shadow copy of that one file, outside the tree.
sed 's/stub::fl::micros()/::micros()/' "$S/platforms/shared/mock/esp/32/drivers/rmt5_peripheral_mock.cpp.hpp" > "$H/shadow/platforms/shared/mock/esp/32/drivers/rmt5_peripheral_mock.cpp.hpp"
# The stub platform's clockless controller is replaced, in a shadow copy outside the tree, by a copy that also makes the
# same packing call the board's controller makes in showPixels (mspm0_pack.h) on the very PixelController FastLED hands
# to the driver, so the wire bytes are taken at the same point of the show and with the same dither phase.
mkdir -p "$H/shadow/platforms/stub"
python3 - "$S/platforms/stub/clockless_channel_stub.h" "$H/shadow/platforms/stub/clockless_channel_stub.h" <<'PY'
import sys
s = open(sys.argv[1]).read()
hook = "virtual void onBeforeEncode(PixelController<RGB_ORDER>& pixels) FL_NO_EXCEPT override\n    {"
assert hook in s
s = s.replace(hook, hook + "\n        { auto p2 = pixels; g_host_wire_n = fl::mspm0PackFrame(p2, g_host_wire); }")
s = s.replace("namespace fl {", '#include "platforms/arm/mspm0/mspm0_pack.h"\nextern unsigned char g_host_wire[]; extern unsigned g_host_wire_n;\nnamespace fl {', 1)
open(sys.argv[2], "w").write(s)
PY
FLAGS=(-std=gnu++17 -O1 -DFASTLED_STUB_IMPL -DUSE_GET_MILLISECOND_TIMER=1 -I"$H/shadow" -I"$S" -w)
cd "$S"
one() { clang++ "${FLAGS[@]}" -c "$1" -o "$H/obj/$(basename "$1" .cpp | tr + _).o"; }
if [ ! -f "$H/obj/.done" ]; then
  export -f one; export H; export FLAGS_STR="${FLAGS[*]}"
  ls fl/build/*.cpp | xargs -P 8 -n 1 bash -c 'read -ra FLAGS <<< "$FLAGS_STR"; one "$0"'
  touch "$H/obj/.done"
fi
clang++ "${FLAGS[@]}" "$HERE/harness.cpp" "$H"/obj/*.o -o "$H/harness"
echo "built $H/harness"
