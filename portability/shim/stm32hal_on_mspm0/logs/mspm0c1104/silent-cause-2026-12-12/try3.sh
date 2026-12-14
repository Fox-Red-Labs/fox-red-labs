#!/bin/bash
cd "$(dirname "$0")/../../.."
D=logs/mspm0c1104/silent-cause-2026-12-12
export BOARD=mspm0c1104 PROBE=MC110001 CONSOLE=/dev/cu.usbmodemMC1100011 BAUD=115200 PARITY=N
python3 ../../../tools/frl/lock.py exec --serial MC110001 -- ./run.sh out/st_tim_timebase-c1104/st_tim_timebase-c1104.out $D/try3-tim_timebase.log 6 > /dev/null 2> $D/try3.err; echo "run.sh rc=$?"
OC="$HOME"/xpack-openocd-0.12.0-7
python3 ../../../tools/frl/lock.py exec --serial MC110001 -- $OC/bin/openocd -s $OC/openocd/scripts -c "gdb port disabled" -c "tcl port disabled" -c "telnet port disabled" -f interface/xds110.cfg -c "adapter serial MC110001" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c "mspm0x.cpu configure -event examine-start {}" -c init -c halt -c "reg pc" -c "reg sp" -c "reg xpsr" -c "mdw 0xE000ED04 1" -c "mdw 0xE000ED28 2" -c "mdw 0x20000000 4" -c "mdw 0x400A1280 1" -c resume -c shutdown 2>&1 | grep -vE "^(Open On-Chip|Info : (clock|XDS|Using|CMSIS|DAP|SWD|SWCLK))" | sed -E 's#~/]+/#~/#g' | cut -c1-160 > $D/try3-halt.txt
cat $D/try3-halt.txt
