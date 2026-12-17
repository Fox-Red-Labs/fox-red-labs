#!/bin/bash
# Counted flash run: flash the counted image (FLASH_ROUNDS set at build), wait, read FLASH_OK and FLASH_BAD and the 1 kB sector over the debug port.
#   ./count.sh <probe serial> <board ccxml> <FLASH_OK address> <FLASH_BAD address> <run number>
# Run from the repository root.
set -e
SERIAL=$1; CCXML=$2; AOK=$3; ABAD=$4; N=$5
L=ports/standby-energy-mspm0l1306/logs
IMG=mspm0l1306/bench/power/energy/build-FLASH-SLEEPCFG-COUNT/energy.out
"${DSLITE:?set DSLITE to the DSLite path}" flash -c "$CCXML" -f -v "$IMG" 2>&1 | sed "s/$SERIAL/<probe serial>/g" > "$L/count-flash-$N.log" || true
sleep ${WAIT:-40}
PROBE=$SERIAL bash mspm0l1306/tools/ocd.sh "init" "halt" "mdw 0x8400 2" "mdw 0x8000 2" "mdw 0x83fc 1" "shutdown" 2>&1 | grep -E "^0x|Error|error" > "$L/count-read-$N.txt" || true
cat "$L/count-read-$N.txt"
