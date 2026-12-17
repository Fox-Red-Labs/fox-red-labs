#!/bin/bash
# Flash one energy image and capture three 25 s EnergyTrace runs of the board's own probe.
#   ./run.sh <TICK|ADC|FLASH> <probe serial> <board ccxml>
# Run from the repository root. DSLite flashes (OpenOCD cannot reach a sleeping chip); etcap.py runs under Rosetta
# because CCStudio's XDS110 library is x86_64 only. Raw output goes to logs/, a few summary lines to the screen.
set -e
MODE=$1; SERIAL=$2; CCXML=$3
P=ports/standby-energy-mspm0l1306; L=$P/logs
IMG=mspm0l1306/bench/power/energy/build-$MODE/energy.out
DSL=${DSLITE:?set DSLITE to the DSLite path from your CCStudio install}
mkdir -p "$L"
python3 tools/preflight_image.py mspm0l1306 "$IMG" > "$L/preflight-$MODE.txt" 2>&1 || true
"$DSL" flash -c "$CCXML" -f -v "$IMG" 2>&1 | sed "s/$SERIAL/<probe serial>/g" > "$L/flash-$MODE.log" || true
sleep 6   # the image waits 3 s, then triggers one software power-on reset so no debug session is left
for N in 1 2 3; do
  arch -x86_64 /usr/bin/python3 tools/energytrace/etcap.py --serial "$SERIAL" --seconds 25 --csv "$L/$MODE-run$N.csv" --json "$L/$MODE-run$N.json" > "$L/$MODE-run$N.txt" 2>&1
  python3 "$P/host/summ.py" "$L/$MODE-run$N.csv" "$MODE-run$N"
done
