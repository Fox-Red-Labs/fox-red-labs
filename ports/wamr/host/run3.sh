#!/bin/bash
# Three proof runs per interpreter on the board (each run loads the image afresh, RAM only). Run from the repo root after build.sh.
#   INTERP=classic ports/wamr/build.sh; INTERP=fast ports/wamr/build.sh   (OUT defaults to ports/wamr/out-wamr-<interp>)
#   ports/wamr/host/run3.sh            -> ports/wamr/logs/proof-<interp>-run{1,2,3}.txt
cd "$(dirname "$0")/../../.." || exit 1
PY=${PY:-python3}
for I in classic fast; do
  for i in 1 2 3; do
    $PY ports/wamr/host/wamr_host.py run ports/wamr/out-wamr-$I/wamr.out ports/wamr/logs/proof-$I-run$i.txt
  done
done
