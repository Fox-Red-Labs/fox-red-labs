#!/bin/bash
# The same test on the other two output modes (buffered ring, asynchronous ring drained by the main loop), then the shipped image again and a second clock check.
# Needs the three images built (see README). bash host/run_modes.sh <console port> <python with pyserial> <probe serial>
cd "$(dirname "$0")/../../.."
PORT=${1:?port}; PY=${2:-python3}; PROBE=${3:?probe}
E=ports/easylogger
for m in async buf; do
  python3 tools/preflight_image.py mspm0l1306 $E/out/test-$m/easylogger.out | tail -1
  python3 tools/frl/frl.py flash --board mspm0l1306 --image $E/out/test-$m/easylogger.out --probe $PROBE > $E/logs/l1306-flash-$m.txt 2>&1; tail -1 $E/logs/l1306-flash-$m.txt
  $PY $E/host/easylogger_test.py --port "$PORT" --log $E/logs/mode-$m > $E/logs/mode-$m.txt 2>&1; tail -2 $E/logs/mode-$m.txt
  python3 $E/host/easylogger_test.py --compare $E/logs/mode-$m.transcript $E/logs/mac.transcript | tail -2 | tee $E/logs/compare-mode-$m.txt
done
python3 tools/frl/frl.py flash --board mspm0l1306 --image $E/out/test/easylogger.out --probe $PROBE > $E/logs/l1306-flash.txt 2>&1; tail -1 $E/logs/l1306-flash.txt
sleep 1
$PY $E/host/clock_check.py --port "$PORT" --log $E/logs/clock | tee $E/logs/clock.txt
