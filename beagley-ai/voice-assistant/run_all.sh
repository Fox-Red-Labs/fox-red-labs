#!/bin/sh
# Wake word, CPU load, end-to-end and Piper runs in one lock window.  PY=<python with wyoming> sh run_all.sh <board ip> [steps]
H=${1:?usage: $0 <board-host>}; STEPS=${2:-"wake load e2e tts"}; PY=${PY:-python3}; D=$(date -u +%F)
[ -n "$NOHOLD" ] || sh ./hold_lock.sh 1500
for s in $STEPS; do case $s in
 lag) $PY -u voice_suite.py lag $H hey_sparky > logs/wake-lag-$D.log 2>&1 ;;
 wake) $PY -u voice_suite.py wake $H hey_sparky > logs/wake-eval-$D.log 2>&1 ;;
 load) for n in 1 2 4; do $PY -u voice_suite.py load $H hey_sparky $n; done > logs/wake-load-$D.log 2>&1 ;;
 e2e)  $PY -u voice_suite.py e2e $H hey_sparky > logs/e2e-$D.log 2>&1 ;;
 tts)  $PY -u voice_suite.py tts $H > logs/piper-wyoming-$D.log 2>&1 ;;
esac; done
echo ALLDONE >> logs/steps-done-$D.log
