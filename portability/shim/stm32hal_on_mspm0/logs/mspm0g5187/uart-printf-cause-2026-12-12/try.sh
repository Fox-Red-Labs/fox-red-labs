#!/bin/bash
# try.sh <try name> <parity N|O|E> [halt]   one flash of out/st_uart_printf, capture 9600 8<parity>1, optional read-only halt
cd "$(dirname "$0")/../../.."
D=logs/mspm0g5187/uart-printf-cause-2026-12-12; N="$1"; P="$2"
export BOARD=mspm0g5187 PROBE=MG020001 CONSOLE=/dev/cu.usbmodemMG0200011 BAUD=9600 PARITY="$P" NOVERIFY=1 RAW="$D/$N.raw"
rm -f "$D/$N.raw"
python3 ../../../tools/frl/lock.py exec --serial MG020001 -- ./run.sh out/st_uart_printf/st_uart_printf.out $D/$N.log 10 > /dev/null 2> $D/$N.err; echo "run.sh rc=$?"
[ -s $D/$N.err ] || rm -f $D/$N.err
if [ "$3" = halt ]; then
OC="$HOME"/xpack-openocd-0.12.0-7
python3 ../../../tools/frl/lock.py exec --serial MG020001 -- $OC/bin/openocd -s $OC/openocd/scripts -c "gdb port disabled" -c "tcl port disabled" -c "telnet port disabled" -f interface/xds110.cfg -c "adapter serial MG020001" -c "adapter speed 2500" -f target/ti_mspm0.cfg -c "mspm0x.cpu configure -event examine-start {}" -c init -c halt -c "reg pc" -c "reg sp" -c "reg xpsr" -c "mdw 0x202000f0 4" -c "mdw 0x40A01100 6" -c "mdw 0x40A01000 3" -c "mdw 0x40A81100 1" -c resume -c shutdown 2>&1 | grep -vE "^(Open On-Chip|Info : (clock|XDS|Using|CMSIS|DAP|SWD|SWCLK))" | sed -E 's#~/]+/#~/#g' | cut -c1-160 > $D/$N-halt.txt
cat $D/$N-halt.txt
fi
