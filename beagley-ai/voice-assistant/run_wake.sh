#!/bin/sh
# Wake word hit and false-trigger run alone in one lock window (real time, about 12 minutes).  PY=<python with wyoming> sh run_wake.sh <board ip>
H=${1:?usage: $0 <board-host>}; PY=${PY:-python3}; D=$(date -u +%F)
sh ./hold_lock.sh 1200
$PY -u voice_suite.py wake $H hey_sparky > logs/wake-eval-rt-$D.log 2>&1
echo ALLDONE >> logs/steps-done-wake-$D.log
