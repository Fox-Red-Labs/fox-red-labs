#!/bin/bash
# read-only halt of the board as try3 left it (no flash): PC, clock registers; nothing written
cd "$(dirname "$0")/../../.."; D=logs/mspm0g5187/uart-printf-cause-2026-12-12; OC="$HOME"/xpack-openocd-0.12.0-7
python3 ../../../tools/frl/lock.py exec --serial MG020001 -- $OC/bin/openocd -s $OC/openocd/scripts -c "gdb port disabled" -c "tcl port disabled" -c "telnet port disabled" -f interface/xds110.cfg -c "adapter serial MG020001" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c "mspm0x.cpu configure -event examine-start {}" -c init -c halt -c "reg pc" -c "mdw 0x202000f0 2" -c "mdw 0x400B0100 2" -c "mdw 0x400B0204 1" -c "mdw 0x40A01100 6" -c resume -c shutdown 2>&1 | grep -E "^(pc|0x)" | sed -E 's#~/]+/#~/#g' > $D/try3b-halt.txt
cat $D/try3b-halt.txt
