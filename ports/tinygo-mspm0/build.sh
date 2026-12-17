#!/bin/bash
# Build a TinyGo program for the LP-MSPM0G3519. BUILD ONLY: never touches a board.
#   ports/tinygo-mspm0/build.sh <program.go> [out-name] [target]     -> out/<out-name>.elf and .size
# Env: TINYGO_SCRATCH (default out/scratch next to this script; 1.2 GB, set it to a folder on a big disk): holds the release tarball and the assembled TinyGo root.
# The TinyGo 0.45.0 macOS arm64 release is downloaded once into $TINYGO_SCRATCH/dl (BSD-3, from github.com/tinygo-org/tinygo).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${TINYGO_SCRATCH:-$HERE/out/scratch}"
VER=0.45.0
mkdir -p "$S/dl"
if [ ! -x "$S/dl/tinygo/bin/tinygo" ]; then
  ( cd "$S/dl" && gh release download "v$VER" -R tinygo-org/tinygo -p "tinygo$VER.darwin-arm64.tar.gz" && tar xzf "tinygo$VER.darwin-arm64.tar.gz" )
fi
ROOT="${TINYGO_ROOT:-$S/root}"
# The root is the release folder plus the overlay. bin, lib and the 900 MB of src/device are linked, not copied (TinyGo needs the top-level src folders to be real folders);
# everything else in src, and targets, are copies so the overlay can add to them.
rm -rf "$ROOT"; mkdir -p "$ROOT/src/device"
R="$S/dl/tinygo"
ln -s "$R/bin" "$ROOT/bin"; ln -s "$R/lib" "$ROOT/lib"
cp -R "$R/targets" "$ROOT/targets"
for d in "$R"/src/*; do n=$(basename "$d"); [ "$n" = device ] || cp -R "$d" "$ROOT/src/$n"; done
for d in "$R"/src/device/*; do ln -s "$d" "$ROOT/src/device/$(basename "$d")"; done
cp -R "$HERE/overlay/." "$ROOT/"
# one edit to upstream: the shared SysTick runtime also covers this chip (see upstream-edits.patch)
patch -s -p1 -d "$ROOT" < "$HERE/upstream-edits.patch"
SRC="$1"; NAME="${2:-$(basename "$SRC" .go)}"; TARGET="${3:-lp-mspm0g3519}"
mkdir -p "$HERE/out"
export TINYGOROOT="$ROOT"
"$ROOT/bin/tinygo" build -target="$TARGET" ${TG_FLAGS:-} -size=short -o "$HERE/out/$NAME.elf" "$SRC" | tee "$HERE/out/$NAME.size"
[ -z "${FULL_SIZE:-}" ] || "$ROOT/bin/tinygo" build -target="$TARGET" ${TG_FLAGS:-} -size=full -o "$HERE/out/$NAME.elf" "$SRC" > "$HERE/out/$NAME.size.full"
