#!/bin/bash
# One script, waited on once: Mac reference run, three board runs (logs/run1..3), board-against-Mac comparison, then the 5.5-minute clock check.
# bash host/run_all.sh <serial-port-of-the-board's-console> [python with pyserial]
cd "$(dirname "$0")/.."
PORT=${1:?port}; PY=${2:-python3}
python3 host/easylogger_test.py --mac --log logs/mac > logs/mac.txt 2>&1; tail -2 logs/mac.txt
for i in 1 2 3; do $PY host/easylogger_test.py --port "$PORT" --log logs/run$i > logs/run$i.txt 2>&1; tail -2 logs/run$i.txt; done
python3 host/easylogger_test.py --compare logs/run1.transcript logs/mac.transcript | tee logs/compare-run1.txt | tail -3
$PY host/clock_check.py --port "$PORT" --log logs/clock | tee logs/clock.txt
