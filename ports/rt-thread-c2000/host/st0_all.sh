#!/bin/bash
# Flash each ST0-test image and run it 3 times. usage: st0_all.sh <builds dir> <log dir>   (FRL_PROBE = probe serial, PORT = its console)
B="$1"; L="$2"; mkdir -p "$L"; REPO="$(cd "$(dirname "$0")/../../.." && pwd)"; CCS=/Applications/ti/ccs2101/ccs/scripting/run.sh
for img in ${IMGS:-st0-upstream st0-port st0-sxm st0d-upstream st0d-port st0d-sxm}; do
  "$CCS" "$REPO/c2000-launchpad/tools/c2kflashback.js" "$B/out-$img/rtt-raw.bin" "$B/out-$img/readback.bin" > "$L/flash-$img.log" 2>&1
  grep -q "verifyBinaryProgram: ok" "$L/flash-$img.log" || { echo "FLASH FAILED $img"; continue; }
  case $img in st0d-*) opt="--direct --secs 20";; *) opt="--secs 60";; esac
  for r in 1 2 3; do
    /usr/bin/python3 "$REPO/ports/rt-thread-c2000/host/st0_run.py" "$PORT" "$L/$img-run$r.txt" $opt | tail -1 | sed "s/^/$img run$r: /"
  done
done
