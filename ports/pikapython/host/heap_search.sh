#!/bin/bash
# usage: heap_search.sh <stack> <heap>: build with that stack and heap, flash, run the two heaviest programs once (one probe, PROBE_SERIAL)
cd "$(dirname "$0")/.."
BC=1 HEAPLD=0 STACK=$1 HEAP=$2 OUT=out-bc bash build.sh 2>&1 | grep -E "error:"
(cd ../../mspm0l1306 && PROBE="${PROBE_SERIAL:?set PROBE_SERIAL}" tools/ocd.sh "reset halt" "program ../ports/pikapython/out-bc/pika.out verify" "reset run" 2>&1 | grep -i "verified")
echo "stack $1 heap $2"
python3 host/bc_run.py --port /dev/cu.usbmodem${PROBE_SERIAL}1 --probe "$PROBE_SERIAL" --runs 1 --tests t_class,t_bench,t_loop,t_func --no-limits 2>&1 | grep -E "PASS|FAIL|got|FatalError|pass counts"
