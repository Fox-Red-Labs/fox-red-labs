#!/bin/bash
# Run each built variant image (see variant_build.sh) once on the board with ostest_round.py, in the order given; waits for an image to appear
# unless its build log says it failed. Logs: logs/variant-<name>.txt.   run_variants.sh <image folder> <name>...
HERE="$(cd "$(dirname "$0")" && pwd)"; D="$1"; shift; PY="${PY:-python3}"
for n in "$@"; do
  while [ ! -f "$D/$n.elf" ] && ! { [ -f "$D/$n.build.log" ] && grep -q "Error\|error:" "$D/$n.build.log" && ! pgrep -f "variant_build.sh $n" >/dev/null; }; do sleep 10; done
  if [ ! -f "$D/$n.elf" ]; then echo "$n: no image (build failed)"; continue; fi
  "$PY" "$HERE/ostest_round.py" "$D/$n.elf" "$HERE/../logs/variant-$n.txt" --runs 1 --label "$n" > "$D/$n.console" 2>&1
  echo "$n: $(grep '^ROUND' "$D/$n.console")"
done
echo RUNALLDONE
