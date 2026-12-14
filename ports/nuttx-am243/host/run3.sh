#!/bin/bash
# Three fresh loads of one image, each a full proof run; logs go to logs/proof-run1..3.txt. One call, wait for it (about 11 minutes).
HERE="$(cd "$(dirname "$0")" && pwd)"; IMG="${1:?image}"; PY="${PY:-python3}"
for n in 1 2 3; do
  "$PY" "$HERE/nuttx_host.py" run "$IMG" "$HERE/../logs/${PREFIX:-proof-run}$n.txt" --ostest-secs 600 > "$HERE/../logs/${PREFIX:-proof-run}$n.console" 2>&1
  grep -E "^RESULT|^SHELL RESULT" "$HERE/../logs/${PREFIX:-proof-run}$n.txt" | tr '\n' ' '; echo
done
