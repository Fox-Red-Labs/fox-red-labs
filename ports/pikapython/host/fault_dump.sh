#!/bin/bash
# usage: fault_dump.sh <module>: run the module under OpenOCD, halt after 6 s, dump the exception frame and the stack, name the code addresses found
cd "$(dirname "$0")/.."
OUT=${DBG:-/tmp/pika-dbg.txt}
(cd ../../mspm0l1306 && PROBE="${PROBE_SERIAL:?set PROBE_SERIAL}" tools/ocd.sh "reset halt" "resume" "sleep 7000" "halt" "reg msp" "reg pc" "mdw 0x20000a00 384" > $OUT 2>&1 &)
sleep 4
python3 host/try.py "$1" > /dev/null
sleep 6
python3 host/symbolize.py out-bc/pika.map $OUT
