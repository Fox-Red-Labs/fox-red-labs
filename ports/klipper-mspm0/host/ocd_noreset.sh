#!/bin/bash
# Run OpenOCD commands against one probe WITHOUT the target script's reset on attach:
#   PROBE=<serial> ocd_noreset.sh "mdw 0x400A1380"
# ti_mspm0.cfg writes PWR_AP SYSRST on examine-start (every attach resets the chip); this removes that handler first.
OCD="${OCD:-$HOME/xpack-openocd-0.12.0-7}"
[ -n "${PROBE:-}" ] || { echo "set PROBE"; exit 3; }
args=(); for c in "$@"; do args+=(-c "$c"); done
"$OCD/bin/openocd" -s "$OCD/openocd/scripts" -f interface/xds110.cfg -c "adapter serial $PROBE" -c "transport select swd" -f target/ti_mspm0.cfg -c 'proc _mspm0_enable_low_power_mode {} {}' -c init "${args[@]}" -c shutdown 2>&1
