#!/bin/bash
# Flash a build_pqc.sh image to the LP-MSPM33C321A and read its report back from RAM, N times (a separate load each time).
#   FRL_PROBE=<your probe's serial> ./run_pqc.sh <image folder> <log prefix> [runs=3]
# <image folder> is build_pqc.sh's output (bench.out and bench.map). The report is the text array pqc_log, finished when
# pqc_flag reads 0x50514301; it is written to <log prefix>.load<k>.txt. No serial port is used (the Education BoosterPack
# covers the backchannel pins). Does not restore the board afterwards: put your own firmware back with frl.
# Builds, not run from this copy: not run since the probe and tool lookup were added.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
D="${1:?image folder}"; P="${2:?log prefix}"; N="${3:-3}"
[ -f "$D/bench.out" ] || { echo "no $D/bench.out: run build_pqc.sh first"; exit 4; }
[ -n "${FRL_PROBE:-}" ] || { echo "set FRL_PROBE=<probe serial> (python3 tools/frl/frl.py detect lists it)"; exit 2; }
mkdir -p "$(dirname "$P")"
for k in $(seq 1 "$N"); do
  python3 "$HERE/read_ram.py" "$D/bench.out" 120 --until pqc_flag=0x50514301 --text pqc_log > "$P.load$k.txt" 2>&1
  echo "load $k exit $?"; tail -1 "$P.load$k.txt"
done
