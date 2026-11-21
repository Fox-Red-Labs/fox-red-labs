#!/bin/bash
# Load the Zephyr R5F echo image into the MCU R5F through remoteproc, wait for the rpmsg-echo channel, ping it, stop the core.
# Run on the board as root, with rpmsg_ping.c and frl-r5f-echo.elf in the current folder. One load per boot: after a stop
# the kernel cannot start this core again (module-reset deassert -19) until the board reboots.
set -u
ELF=${1:-frl-r5f-echo.elf}; N=${N:-1000}
RP=$(dirname "$(grep -l '^79000000.r5f$' /sys/class/remoteproc/*/name)")
echo "core $RP state=$(cat $RP/state) firmware=$(cat $RP/firmware) loadavg=$(cat /proc/loadavg)"
ORIG=$(cat $RP/firmware)
[ "$(cat $RP/state)" = offline ] || { echo "core not offline"; exit 3; }
gcc -O2 -o rpmsg_ping rpmsg_ping.c || exit 4
ls /dev/rpmsg[0-9]* 2>/dev/null | sort > /tmp/rpmsg.before
cp "$ELF" /lib/firmware/$ELF && sha256sum /lib/firmware/$ELF
echo "$ELF" > $RP/firmware
D0=$(dmesg | wc -l)
T0=$(date +%s.%N)
echo start > $RP/state; RC=$?
T1=$(date +%s.%N)
echo "start rc=$RC"
DEV=""
for i in $(seq 1 1000); do
  DEV=$(ls -d /sys/bus/rpmsg/devices/*rpmsg-echo* 2>/dev/null | head -1)
  [ -n "$DEV" ] && break
  sleep 0.01
done
T2=$(date +%s.%N)
echo "channel: ${DEV:-none}"
awk -v a=$T0 -v b=$T1 -v c=$T2 'BEGIN{printf "echo start returned after %.3f s; rpmsg-echo channel visible after %.3f s from start\n", b-a, c-a}'
echo "--- trace0 after start"; cat /sys/kernel/debug/remoteproc/$(basename $RP)/trace0
if [ -n "$DEV" ]; then
  echo rpmsg_chrdev > $DEV/driver_override
  echo $(basename $DEV) > /sys/bus/rpmsg/drivers/rpmsg_chrdev/bind
  sleep 0.3
  ls /dev/rpmsg[0-9]* 2>/dev/null | sort > /tmp/rpmsg.after
  CD=$(comm -13 /tmp/rpmsg.before /tmp/rpmsg.after | head -1)
  echo "char device: ${CD:-none}"
  if [ -n "$CD" ]; then
    echo "loadavg before pings: $(cat /proc/loadavg)"
    for s in 16 64 256; do ./rpmsg_ping $CD $s $N 100 ping-$s.raw; done
    echo "--- realtime priority (chrt -f 50), 16 bytes"
    chrt -f 50 ./rpmsg_ping $CD 16 $N 100 ping-16-rt.raw
    echo "loadavg after pings: $(cat /proc/loadavg)"
  fi
fi
sleep 2
echo "--- trace0 after pings"; cat /sys/kernel/debug/remoteproc/$(basename $RP)/trace0
T3=$(date +%s.%N)
echo stop > $RP/state; RC=$?
T4=$(date +%s.%N)
awk -v a=$T3 -v b=$T4 -v rc=$RC 'BEGIN{printf "stop rc=%d took %.3f s\n", rc, b-a}'
echo "state after stop: $(cat $RP/state)"
echo "$ORIG" > $RP/firmware
echo "firmware attribute restored: $(cat $RP/firmware)"
echo "--- dmesg since start"; dmesg | tail -n +$((D0+1))
