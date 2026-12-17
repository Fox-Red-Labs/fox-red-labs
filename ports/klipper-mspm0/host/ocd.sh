#!/bin/bash
# Run OpenOCD commands against one probe: PROBE=<serial> ocd.sh "cmd1" "cmd2" ...  (OCD = xPack OpenOCD folder)
OCD="${OCD:-$HOME/xpack-openocd-0.12.0-7}"
[ -n "${PROBE:-}" ] || { echo "set PROBE"; exit 3; }
args=(); for c in "$@"; do args+=(-c "$c"); done
"$OCD/bin/openocd" -s "$OCD/openocd/scripts" -f interface/xds110.cfg -c "adapter serial $PROBE" -c "transport select swd" -f target/ti_mspm0.cfg -c init "${args[@]}" -c shutdown 2>&1
