#!/bin/bash
# Load the Zephyr R5F echo image once, bind rpmsg_char, run stream.c three times (sizes 16 64 256 496) plus once under chrt -f 50, stop the core.
# Run on the board as root in the folder holding stream.c and frl-r5f-echo.elf, right after a reboot. Same load lines as run.sh.
set -u
ELF=${1:-frl-r5f-echo.elf}; N=${N:-20000}
RP=$(dirname "$(grep -l '^79000000.r5f$' /sys/class/remoteproc/*/name)")
[ "$(cat $RP/state)" = offline ] || { echo "core not offline"; exit 3; }
gcc -O2 -pthread -o stream stream.c || exit 4
ls /dev/rpmsg[0-9]* 2>/dev/null | sort > /tmp/rpmsg.before
cp "$ELF" /lib/firmware/$ELF; ORIG=$(cat $RP/firmware); echo "$ELF" > $RP/firmware
D0=$(dmesg | wc -l)
echo start > $RP/state; echo "start rc=$?"
DEV=""; for i in $(seq 1 1000); do DEV=$(ls -d /sys/bus/rpmsg/devices/*rpmsg-echo* 2>/dev/null | head -1); [ -n "$DEV" ] && break; sleep 0.01; done
echo "channel: ${DEV:-none}"
if [ -n "$DEV" ]; then
  echo rpmsg_chrdev > $DEV/driver_override; echo $(basename $DEV) > /sys/bus/rpmsg/drivers/rpmsg_chrdev/bind; sleep 0.3
  ls /dev/rpmsg[0-9]* 2>/dev/null | sort > /tmp/rpmsg.after; CD=$(comm -13 /tmp/rpmsg.before /tmp/rpmsg.after | head -1); echo "char device: ${CD:-none}"
  if [ -n "$CD" ]; then
    for r in 1 2 3; do echo "## stream run $r temp $(cat /sys/class/thermal/thermal_zone0/temp)"; timeout 300 ./stream $CD $N; echo "rc=$?"; dmesg | tail -2 | cut -c1-150; done
    echo "## stream chrt -f 50"; timeout 300 chrt -f 50 ./stream $CD $N; echo "rc=$?"
  fi
fi
echo "--- trace0"; cat /sys/kernel/debug/remoteproc/$(basename $RP)/trace0 | tail -5
echo stop > $RP/state; echo "stop rc=$?; state $(cat $RP/state)"; echo "$ORIG" > $RP/firmware
echo "--- dmesg since start"; dmesg | tail -n +$((D0+1)) | tail -25
