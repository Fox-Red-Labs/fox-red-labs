#!/bin/bash
# Host-only proof (no board, no probe): write compile_commands.json for the C28x ports, parse every file with clang with and without the shim, run clangd --check on 3 files.
#   bash proof.sh        (run from the repo root or from here; needs clang, clangd and C2000Ware)
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; cd "$ROOT"; mkdir -p "$HERE/out" "$HERE/logs"
SRCS=$(ls -d ports/*-c2000/board ports/stm32-foc-c2000 | grep -v littlefs)
python3 "$HERE/host/gen_compile_commands.py" -o "$HERE/out/compile_commands.json" \
  -I third-party/c2000ware-freertos/kernel/FreeRTOS/Source/portable/CCS/C2000_C28x -I third-party/rt-thread/include -I ports/nanopb-c2000/gen $SRCS > "$HERE/logs/gen.txt"
for i in 1 2 3; do python3 "$HERE/host/check_all.py" "$HERE/out/compile_commands.json" "$HERE/logs/check-shim-run$i.txt" | head -1; done
python3 "$HERE/host/check_all.py" "$HERE/out/compile_commands.json" --no-shim "$HERE/logs/check-noshim.txt" | head -1
for f in ports/cmac-c2000/board/main.c ports/bode-c2000/board/main.c ports/nanomodbus-c2000/board/hw.c; do
  n=$(basename "$(dirname "$(dirname "$f")")"); clangd --compile-commands-dir="$HERE/out" --check="$f" > "$HERE/logs/clangd-check-$n.txt" 2>&1
  echo "$n: $(tail -1 "$HERE/logs/clangd-check-$n.txt" | sed 's/^.*\] //')"
done
sed -i "" "s#$HOME#<home>#g" "$HERE"/logs/*.txt
