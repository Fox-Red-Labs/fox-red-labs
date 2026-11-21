#!/bin/bash
# Compile every Energia built-in example sketch, unmodified, against the foxredlabs:mspm0 package. Build only.
# Usage: run.sh <Energia checkout>/build/shared/examples <out dir> [alias]
#   alias: also force-include energia_compat.h (only needed for a package older than 2026-11-14; the names are in variant.h now)
# Energia checkout: git clone --depth 1 --filter=blob:none --sparse https://github.com/energia/Energia.git
#                   then: git sparse-checkout set build/shared/examples   (run of 2026-11-14 used commit 7afdf1e)
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$1"; OUT="$2"; FQBN=foxredlabs:mspm0:lp_mspm0g3507
PLAT="$(arduino-cli core list --json | python3 -c 'import json,sys; d=json.load(sys.stdin); p=[x for x in d.get("platforms",d) if x.get("id")=="foxredlabs:mspm0"][0]; print(p.get("install_dir") or "")' 2>/dev/null)"
[ -n "$PLAT" ] || PLAT="$HOME/Library/Arduino15/packages/foxredlabs/hardware/mspm0/0.1.0"
EXTRA=""
[ "$3" = "alias" ] && EXTRA="$(grep '^compiler.cpp.flags=' "$PLAT/platform.txt" | cut -d= -f2-) -include $HERE/energia_compat.h"
mkdir -p "$OUT/logs"; : > "$OUT/results.tsv"
find "$SRC" -name '*.ino' -exec dirname {} \; | sort -u | while read -r d; do
  name=$(basename "$d"); cat=$(echo "$d" | sed "s|$SRC/||" | cut -d/ -f1)
  [ -f "$d/$name.ino" ] || { printf "%s\t%s\tskip\tno main sketch file\n" "$cat" "$name" >> "$OUT/results.tsv"; continue; }
  if arduino-cli compile -b "$FQBN" ${EXTRA:+--build-property "compiler.cpp.flags=$EXTRA"} --build-path "$OUT/build/$name" "$d" > "$OUT/logs/$cat--$name.log" 2>&1; then
    printf "%s\t%s\tpass\t\n" "$cat" "$name" >> "$OUT/results.tsv"
  else
    why=$(grep -m1 -E "error:|Error" "$OUT/logs/$cat--$name.log" | sed 's/.*error: //' | cut -c1-140)
    printf "%s\t%s\tfail\t%s\n" "$cat" "$name" "$why" >> "$OUT/results.tsv"
  fi
  rm -rf "$OUT/build/$name"
done
