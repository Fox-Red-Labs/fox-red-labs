#!/bin/bash
# Rehearse the halt-then-program path on an MSPM0C1104: halt the core at its first instruction through the power
# access port, program an image with verify, release. Writes only the image's sectors; no mass erase, no NONMAIN.
# Usage: PROBE=<probe serial> OCD=<xPack OpenOCD folder> host/recover_program.sh <image.bin> <log-prefix>
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
IMG="$1"; LOG="$2"; S=(-s "$OCD/openocd/scripts")
Q=(-c "gdb port disabled" -c "tcl port disabled" -c "telnet port disabled" -f interface/xds110.cfg -c "adapter serial $PROBE")
t0=$(date +%s.%N)
"$OCD/bin/openocd" "${S[@]}" "${Q[@]}" -c "transport select swd" -c "adapter speed 100" -c "reset_config srst_only srst_nogate" \
  -c "swd newdap c1104 cpu -expected-id 0" -c "dap create c1104.dap -chain-position c1104.cpu" \
  -f "$REPO/mspm0c1104/bench/recover_halt.tcl" -c init -c c1104_release_nrst -c c1104_halt -c shutdown 2>&1 | sed "s/$PROBE/<probe serial>/g" > "$LOG-halt.log"
t1=$(date +%s.%N)
"$OCD/bin/openocd" "${S[@]}" "${Q[@]}" -c "adapter speed 100" -c "reset_config srst_only srst_nogate" -c "set DAP_SWD_ID 0x6ba02477" -f target/ti_mspm0.cfg \
  -c "mspm0x.cpu configure -event examine-start {}" -c init -c halt -c "flash write_image erase $IMG 0x0 bin" -c "verify_image $IMG 0x0 bin" \
  -c "mww 0xE000EDFC 0" -c "mww 0xE000EDF0 0xA05F0000" -c mspm0_board_reset -c shutdown 2>&1 | sed "s/$PROBE/<probe serial>/g" > "$LOG-program.log"
t2=$(date +%s.%N)
printf 'halt %.2f s, program+verify+start %.2f s\n' "$(echo "$t1 - $t0" | bc)" "$(echo "$t2 - $t1" | bc)"
