#!/bin/bash
# The same test on the other two output modes (buffered ring, asynchronous ring drained by the main loop), then the shipped image again and a second clock check.
# Needs the three images built (see README). bash host/run_modes.sh <console port> <python with pyserial> <probe serial>
cd "$(dirname "$0")/../../.."
PORT=${1:?port}; PY=${2:-python3}; PROBE=${3:?probe}
E=ports/easylogger
L=${LOGDIR:-out-logs}; case "$L" in /*) ;; *) L=$E/$L;; esac; mkdir -p "$L"   # LOGDIR=<folder> (relative to ports/easylogger) sets another folder (default out-logs, never the shipped logs/); it must hold the Mac transcript (mac.transcript) from run_all.sh
for m in async buf; do
  python3 tools/preflight_image.py mspm0l1306 $E/out/test-$m/easylogger.out | tail -1
  python3 tools/frl/frl.py flash --board mspm0l1306 --image $E/out/test-$m/easylogger.out --probe $PROBE > $L/l1306-flash-$m.txt 2>&1; tail -1 $L/l1306-flash-$m.txt
  $PY $E/host/easylogger_test.py --port "$PORT" --log $L/mode-$m > $L/mode-$m.txt 2>&1; tail -2 $L/mode-$m.txt
  python3 $E/host/easylogger_test.py --compare $L/mode-$m.transcript $L/mac.transcript | tail -2 | tee $L/compare-mode-$m.txt
done
python3 tools/frl/frl.py flash --board mspm0l1306 --image $E/out/test/easylogger.out --probe $PROBE > $L/l1306-flash.txt 2>&1; tail -1 $L/l1306-flash.txt
sleep 1
$PY $E/host/clock_check.py --port "$PORT" --log $L/clock | tee $L/clock.txt
