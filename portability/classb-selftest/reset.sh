#!/bin/bash
# Reset the board without reflashing, the way the run plan's runs 2 and 3 need: blank the watchdog marker page, then pulse NRST and let the chip run for 1.5 s with the debugger still attached but not halting.
#   PROBE=<probe serial> OPENOCD=<xPack OpenOCD binary> bash reset.sh [marker-addr, default 0x1F800]
set -e
MARK="${1:-0x1F800}"; : "${PROBE:?}" "${OPENOCD:?}"
"$OPENOCD" -f interface/xds110.cfg -c "adapter serial $PROBE" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c "reset_config srst_only srst_nogate" -c init -c halt \
  -c "flash erase_sector 0 $((MARK / 1024)) $((MARK / 1024))" -c "adapter assert srst" -c "sleep 100" -c "adapter deassert srst" -c "sleep 1500" -c shutdown > /dev/null 2>&1
