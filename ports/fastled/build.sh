#!/bin/bash
# Build FastLED sketches for the LP-MSPM0G3507 with the foxredlabs:mspm0 Arduino package. BUILD ONLY: never touches a probe.
#   ports/fastled/build.sh stage                 stage FastLED (third-party/fastled + board overlay + patch) into $OUT/user/libraries
#   ports/fastled/build.sh stock                 build the four stock examples, unchanged: Blink ColorPalette Cylon DemoReel100
#   ports/fastled/build.sh sketch <dir> <name>   build one sketch (a folder with <name>.ino)
# Env: OUT (default ./out-fastled), CPPX (extra compiler flags for every file, e.g. the two defines the proof sketch needs, see test/fastled_proof/fastled_proof.ino; the package's platform.txt has no extra_flags hook, so they ride in compiler.optimization, which every compile line carries; arduino-cli rewrites compiler.warning_flags itself).
# Needs: arduino-cli with the foxredlabs:mspm0 package installed (ports/arduino-core-ti/README.md, Install), `patch`.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
OUT="${OUT:-$PWD/out-fastled}"; FQBN=foxredlabs:mspm0:lp_mspm0g3507
export ARDUINO_DIRECTORIES_USER="$OUT/user"
FASTLED_SHA=dfbe01557ab6d30d0c351fd2838208048cded812   # FastLED 3.10.9
fastled_src() {  # the FastLED tree: third-party/fastled when it holds the source, else a pinned upstream fetch beside it
  local T="$REPO/third-party/fastled"
  if [ -f "$T/src/FastLED.h" ]; then echo "$T"; return; fi
  T="$T/upstream"
  if [ ! -f "$T/src/FastLED.h" ]; then
    rm -rf "$T"; mkdir -p "$T"
    (cd "$T" && git init -q && git fetch -q --depth 1 https://github.com/FastLED/FastLED.git "$FASTLED_SHA" && git checkout -q FETCH_HEAD) >&2 || { echo "FETCH FAILED: FastLED $FASTLED_SHA" >&2; exit 1; }
    rm -rf "$T/.git" "$T/src/platforms/wasm/compiler"   # the same tree as the measured copy (third-party/fastled/README.md)
  fi
  echo "$T"
}
stage() {
  local L="$OUT/user/libraries/FastLED" F
  F="$(fastled_src)" || exit 1
  rm -rf "$L"; mkdir -p "$L/examples"
  cp -R "$F/src" "$F/LICENSE" "$F/library.properties" "$L/"
  for e in Blink ColorPalette Cylon DemoReel100; do cp -R "$F/examples/$e" "$L/examples/"; done
  cp -R "$HERE/board/overlay/src/." "$L/src/"
  (cd "$L" && patch -p1 -s < "$HERE/board/fastled-3.10.9-mspm0.patch") || { echo "PATCH FAILED"; exit 1; }
  echo "staged $L"
}
build() {  # build <name> <sketch folder> [extra args]
  local n="$1" sk="$2"; shift 2
  mkdir -p "$OUT/log" "$OUT/bld"
  if arduino-cli compile -b $FQBN --build-path "$OUT/bld/$n" --output-dir "$OUT/bin/$n" ${CPPX:+--build-property "compiler.optimization=-O2 $CPPX"} "$@" "$sk" > "$OUT/log/$n.log" 2>&1; then
    echo "OK   $n: $(grep -E 'Sketch uses' "$OUT/log/$n.log" | sed 's/Sketch uses //;s/ of program.*//') flash, $(grep -E 'Global variables' "$OUT/log/$n.log" | sed 's/Global variables use //;s/ of dynamic.*//') RAM"
  else echo "FAIL $n"; grep -m3 error "$OUT/log/$n.log"; return 1; fi
}
case "${1:-}" in
  stage) stage;;
  stock) [ -d "$OUT/user/libraries/FastLED" ] || stage; for e in Blink ColorPalette Cylon DemoReel100; do build $e "$OUT/user/libraries/FastLED/examples/$e"; done;;
  sketch) [ -d "$OUT/user/libraries/FastLED" ] || stage; build "$3" "$2";;
  *) sed -n 2,6p "$0"; exit 2;;
esac
