#!/bin/bash
# One script, waited on once: Mac reference run, three board runs (run1..3), board-against-Mac comparison, then the 5.5-minute clock check.
# LOGDIR=<folder> sets where the logs go (default out-logs, never the shipped logs/).
# bash host/run_all.sh <serial-port-of-the-board's-console> [python with pyserial]
cd "$(dirname "$0")/.."
PORT=${1:?port}; PY=${2:-python3}; L=${LOGDIR:-out-logs}; mkdir -p "$L"
python3 host/easylogger_test.py --mac --log $L/mac > $L/mac.txt 2>&1; tail -2 $L/mac.txt
for i in 1 2 3; do $PY host/easylogger_test.py --port "$PORT" --log $L/run$i > $L/run$i.txt 2>&1; tail -2 $L/run$i.txt; done
python3 host/easylogger_test.py --compare $L/run1.transcript $L/mac.transcript | tee $L/compare-run1.txt | tail -3
$PY host/clock_check.py --port "$PORT" --log $L/clock | tee $L/clock.txt
