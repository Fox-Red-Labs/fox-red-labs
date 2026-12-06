#!/bin/bash
# one image, three runs: campaign.sh <model> <kernels> <n or files> [tag prefix]
# Needs FRL_PORT=<the board console serial port> and FRL_CCXML or FRL_PROBE (see flash.sh); W is the work folder with venv/, models/, data/prep/, hostarena/host_tflm and out/ (default ports/mlperf-tiny-tflm/out-work).
P="$(cd "$(dirname "$0")/.." && pwd)"; W="${W:-$P/out-work}"; L="${LOGDIR:-$W/logs}"; mkdir -p "$L/results"   # the shipped proof logs in logs/ are not written
m=$1; k=$2; n=$3
[ -n "${FRL_PORT:-}" ] || { echo "Set FRL_PORT to the board console serial port (no default)."; exit 2; }
$P/flash.sh $W/out/$m-$k/$m-$k.out | grep verification
sleep 2
for r in 1 2 3; do
  if [ $m = ad ]; then
    $W/venv/bin/python -I $P/host/run_ad.py --port "$FRL_PORT" --tflite $W/models/ad_int8.tflite --data $W/data/prep/ad.npz --files $n --seed $r --host-tflm $W/hostarena/host_tflm --out $L/results --tag run$r 2>&1 | grep -v INFO > $L/run-$m-$k-$r.log; rc=${PIPESTATUS[0]}
  else
    $W/venv/bin/python -I $P/host/run_eval.py --port "$FRL_PORT" --model $m --tflite $W/models/${m}_int8.tflite --data $W/data/prep/$m.npz --n $n --seed 1 --host-tflm $W/hostarena/host_tflm --out $L/results --tag run$r 2>&1 | grep -v INFO > $L/run-$m-$k-$r.log; rc=${PIPESTATUS[0]}
  fi
  [ "$rc" = 0 ] || echo "ENDED run $r: host script status $rc (143 is SIGTERM, 137 is SIGKILL)" >> $L/run-$m-$k-$r.log
  tail -1 $L/run-$m-$k-$r.log | cut -c1-400
done
