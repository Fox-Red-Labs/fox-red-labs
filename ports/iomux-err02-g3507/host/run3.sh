#!/bin/bash
# Three runs of the IOMUX probe on one flashed image: a board reset before each run, 3 rounds a run, raw text to logs/.
# Usage: run3.sh <probe serial> <tag> (tag names the log files: logs/run-<tag>-1.txt ...). Needs pyserial in PYTHON (default python3).
SERIAL="$1"; TAG="$2"; HERE="$(cd "$(dirname "$0")" && pwd)"; PY="${PYTHON:-python3}"
for n in 1 2 3; do
  "$PY" "$HERE/capture.py" --serial "$SERIAL" --rounds 3 --timeout 120 --out "$HERE/../logs/run-$TAG-$n.txt" > /dev/null & CP=$!
  sleep 1; python3 "$HERE/reset.py" "$SERIAL" > /dev/null 2>&1; wait $CP
  echo "run $n: $(grep -c '^ *[0-9.]* TEST' "$HERE/../logs/run-$TAG-$n.txt") TEST lines, bad-total $(grep -h 'TEST' "$HERE/../logs/run-$TAG-$n.txt" | sed -E 's/.* bad=([0-9]+).*/\1/' | awk '{s+=$1} END{print s+0}')"
done
