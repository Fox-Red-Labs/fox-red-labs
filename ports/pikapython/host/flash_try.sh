#!/bin/bash
# usage: flash_try.sh <stack> <heap> <module>...   build the bytecode image with that stack and heap, flash it, run the modules once
cd "$(dirname "$0")/.."
S=$1; H=$2; shift 2
BC=1 STACK=$S HEAP=$H OUT=out-bc bash build.sh 2>&1 | grep -E "^ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+|error:|undefined"
(cd ../../mspm0l1306 && PROBE="${PROBE_SERIAL:?set PROBE_SERIAL}" tools/ocd.sh "reset halt" "program ../ports/pikapython/out-bc/pika.out verify" "reset run" 2>&1 | grep -i "verified")
echo "stack $S heap $H"
python3 host/try.py "$@"
