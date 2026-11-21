#!/bin/sh
# sweep.sh SECONDS ROUNDS PLACEMENT...   runs each placement once a round, in turn, so heat and time drift land on all of them alike.
S=$1; R=$2; shift 2; cd /root/frl/loadmap; rm -f out/HOT
r=1; while [ $r -le $R ]; do
  for p in "$@"; do
    [ -e out/HOT ] && { echo "stopped: heat cut-off"; exit 1; }
    sh run.sh $p-$r $S $p
    n=0; while [ $(cat /sys/class/thermal/thermal_zone2/temp) -gt ${COOL:-80500} ] && [ $n -lt 15 ]; do sleep 10; n=$((n+1)); done   # no heatsink: let it cool
  done
  r=$((r+1))
done
echo sweep-finished
