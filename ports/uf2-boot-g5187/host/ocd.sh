#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Run OpenOCD commands against one probe without resetting the chip on attach: ocd.sh <probe serial> '<command>' ...
# OCD is the xPack OpenOCD folder (default ~/xpack-openocd-0.12.0-7). The target file's examine-start hook (a system reset)
# is removed, so a halt shows where the program is. Reads only unless you pass a write command.
set -u
OCD="${OCD:-$HOME/xpack-openocd-0.12.0-7}"; P="$1"; shift
A=(); for c in "$@"; do A+=(-c "$c"); done
"$OCD/bin/openocd" -s "$OCD/openocd/scripts" -c "adapter driver xds110" -c "adapter serial $P" -c "adapter speed 2500" -c "set DAP_SWD_ID 0x6ba02477" \
  -f target/ti_mspm0.cfg -c "mspm0x.cpu configure -event examine-start {}" -c "gdb_port disabled" -c "tcl_port disabled" -c "telnet_port disabled" \
  -c "catch {init}" -c "mspm0x.cpu arp_examine" "${A[@]}" -c "shutdown" 2>&1
