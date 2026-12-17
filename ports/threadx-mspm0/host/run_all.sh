#!/bin/bash
# Three proof runs, each from a fresh flash of out/test/threadx.out: bash host/run_all.sh <probe serial> <serial port> [python]
# One run is about 6 minutes (the checks take under a minute, the clock window 5.5 minutes).
cd "$(dirname "$0")/.."
PY=${3:-python3}
for i in 1 2 3; do
  $PY host/threadx_test.py --port "$2" --flash "$1" --image out/test/threadx.out --log logs/run$i | grep -v '^#'
done
