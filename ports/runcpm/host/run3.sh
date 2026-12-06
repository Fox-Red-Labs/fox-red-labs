#!/bin/bash
# Three proof runs on the board, each a fresh RAM load of the image, each with the full exerciser. Logs: logs/proof-run1..3.txt
# Needs the probe lock (see the brief), ports/runcpm/build.sh done, CCStudio and pyserial (set PY to a Python that has it).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$HERE/.."
PY="${PY:-python3}"
for n in 1 2 3; do
  echo "run $n: $("$PY" "$HERE/runcpm_host.py" run "$P/out-runcpm/runcpm.out" "$P/logs/proof-run$n.txt" --zex doc --groups 67)"
done
