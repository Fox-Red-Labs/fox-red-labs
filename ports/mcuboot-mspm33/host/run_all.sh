#!/bin/bash
# The proof: three runs with the software-hash bootloader, three with the SHAW-hash bootloader, 8 random resets inside the swap per run.
#   host/run_all.sh <probe serial>      logs go to logs/run-<variant><n>.txt
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; SER="$1"; PY="${PYTHON:-python3}"
for v in sw hw; do for n in 1 2 3; do
  "$PY" "$HERE/mcuboot_test.py" --probe "$SER" --variant $v --trials 8 --seed $((n * 1000 + 7)) > "$HERE/../logs/run-$v$n.txt" 2>&1
  tail -1 "$HERE/../logs/run-$v$n.txt"
done; done
