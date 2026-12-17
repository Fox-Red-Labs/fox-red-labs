#!/bin/bash
# Build Klipper for the LP-MSPM0G3507. BUILD ONLY: never touches a probe or a board.
#   ports/klipper-mspm0/build.sh [defconfig]     default board/defconfig; image goes to ports/klipper-mspm0/out/
# Env: KLIPPER (clone of Klipper at the pinned commit, no default),
#      BENCH=1 builds with CONFIG_WANT_... unchanged but adds the benchmark commands (see host/bench.sh).
# Lays this port's src/mspm0 and the TI register headers (lib/mspm0) over the clone and applies the two-line
# src/Kconfig patch; the pinned commit is in third-party/klipper/README.md. Needs arm-none-eabi-gcc 14 with newlib.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
KLIPPER="${KLIPPER:?set KLIPPER to a clone of Klipper at the pinned commit}"
CFG="${1:-$HERE/board/defconfig}"
OUT="${OUT:-$HERE/out}"
mkdir -p "$OUT"
rsync -a --delete "$HERE/board/src-mspm0/" "$KLIPPER/src/mspm0/"
mkdir -p "$KLIPPER/lib/mspm0/include"
rsync -a "$HERE/board/vendor/" "$KLIPPER/lib/mspm0/include/"
if ! grep -q MACH_MSPM0 "$KLIPPER/src/Kconfig"; then (cd "$KLIPPER" && patch -p1 < "$HERE/board/klipper-kconfig.patch" >/dev/null); fi
if ! grep -q __linux__ "$KLIPPER/klippy/chelper/pyhelper.c"; then (cd "$KLIPPER" && patch -p1 < "$HERE/board/klippy-macos.patch" >/dev/null); fi
cd "$KLIPPER"
rm -rf out
cp "$CFG" .config
make olddefconfig >/dev/null 2>&1
make CPP=arm-none-eabi-cpp -j8 > "$OUT/build.log" 2>&1 || { echo "BUILD FAILED"; grep -E "error|Error" "$OUT/build.log" | head -20; exit 1; }
cp out/klipper.bin out/klipper.elf out/klipper.dict "$OUT/"; cp out/compile_time_request.txt "$OUT/" 2>/dev/null || true
arm-none-eabi-size "$OUT/klipper.elf" | tail -1 | awk '{printf "klipper text=%d data=%d bss=%d flash=%d ram=%d\n",$1,$2,$3,$1+$2,$2+$3}' | tee "$OUT/size.txt"
