#!/bin/bash
# usage: run_build.sh default|small   (PROBE_SERIAL in env). Flash with frl, then fault set 3 runs.
M=$1; F=ports/crashdump-mspm0/logs/final-mspm0c1104; B=ports/crashdump-mspm0/out-final-mspm0c1104/build/mspm0c1104
python3 tools/frl/frl.py flash --board mspm0c1104 --probe "$PROBE_SERIAL" --image $B/crashdump-$M/crashdump-$M.out > $F/flash-$M.txt 2>&1 || { echo FLASH FAIL; tail -5 $F/flash-$M.txt; exit 1; }
tail -3 $F/flash-$M.txt
python3 tools/frl/lock.py exec --serial "$PROBE_SERIAL" -- python3 ports/crashdump-mspm0/board/run_small.py --board mspm0c1104 --elf $B/crashdump-$M/crashdump-$M.out --logs $F --tag $M > $F/run-summary-$M.txt 2>&1
tail -4 $F/run-summary-$M.txt
