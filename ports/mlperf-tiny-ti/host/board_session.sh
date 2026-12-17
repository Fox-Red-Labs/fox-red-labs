#!/bin/bash
# MLPerf Tiny on a connected LP-MSPM33C321A: for each model flash its image, 3 performance runs, then accuracy runs.
#   host/board_session.sh <probe serial> <datasets folder> <out folder> [models]      (models: "kws ic ad")
# Back the board up first and restore it after; this script does neither. It writes main flash only, through tools/frl.
# Visual wake words is not here: frl stopped while writing its 417.4 kB image. The README's last section writes it another way.
# FRL_REPO: the repository whose tools/frl drives the probe (default: this one). SPDX-License-Identifier: BSD-3-Clause
SER=$1; DATA=$(cd "$2" && pwd); mkdir -p "$3"; OUT=$(cd "$3" && pwd); MODELS=${4:-"kws ic ad"}
cd "$(dirname "$0")/.." || exit 1
REPO=${FRL_REPO:-$(cd ../.. && pwd)}; PY=$PWD/out-work/venv/bin/python; PORT=/dev/cu.usbmodem${SER}1
run() { # name, then run_runner.py arguments
  local n=$1; shift
  "$PY" host/run_runner.py --port "$PORT" --baud 115200 --data "$DATA" --out "$OUT/$n" "$@" > "$OUT/$n.out" 2>&1
  echo "$n exit $?: $(grep -E 'Median throughput|Top 1%|AUC' "$OUT/$n.out" | sed 's/.*mlperf: *//' | tr '\n' ';') $(sed -n 's/.*\("errors".*\)}/\1/p' "$OUT/$n.out" | tail -1)"
}
for m in $MODELS; do
  # inferences per window, for 10 s or more a window and under the runner's 30 s limit
  case $m in kws) I=200; A="3 1000";; ic) I=50; A="1 200";; ad) I=2500; A="1 2";; *) echo "model? kws|ic|ad"; exit 1;; esac
  IMG=$PWD/out-work/m33/$m-cmsis/$m-cmsis.out
  (cd "$REPO" && python3 tools/preflight_image.py mspm33c321a "$IMG" && python3 tools/frl/frl.py flash --board mspm33c321a --image "$IMG" --probe "$SER") > "$OUT/$m-flash.txt" 2>&1 \
    || { echo "$m FLASH FAILED"; tail -5 "$OUT/$m-flash.txt"; exit 1; }
  echo "$m $(tail -1 "$OUT/$m-flash.txt")"
  for k in 1 2 3; do run $m-p-$k --mode p --infer $I; done
  set -- $A
  for k in $(seq 1 $1); do run $m-a-$k --mode a --limit $2; done
done
echo SESSION DONE
