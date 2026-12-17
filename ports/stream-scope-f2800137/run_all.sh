#!/bin/bash
# Every measurement of the README, in order. Board must hold the image (bash load.sh). Logs go to logs/.
#   PROBE=<probe serial> PY=<python with pyserial> bash run_all.sh
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; PY="${PY:-python3}"; PORT="/dev/cu.usbmodem${PROBE:?set PROBE}1"
cd "$HERE/host"
for run in 1 2 3; do
  $PY bench.py "$PORT" cost "$HERE/logs/cost-run$run" --seconds 6 > /dev/null
done
for nch in 1 2 4 8; do      # highest clean sample rate, interrupt rate varied, then pushed past it
  $PY bench.py "$PORT" search "$HERE/logs/rate-n${nch}" --nch $nch --seconds 10 > /dev/null
done
for nch in 1 2 4 8; do      # interrupt fixed at 50 kHz, whole decimations
  $PY bench.py "$PORT" search "$HERE/logs/rate50k-n${nch}" --nch $nch --seconds 10 --confirm-seconds 30 --fixed50k > /dev/null
done
echo done
