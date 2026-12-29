#!/bin/bash
# Mac side, after mcan_boot.sh (TI's MCAN overlay, can0..can2 up). Job 04 run steps: per iface, 1 Mbit/s arbitration,
# 5 Mbit/s data, CAN FD, controller internal loopback; 3 runs of 8 B BRS, 64 B BRS, 64 B no BRS, 20000 frames each; error
# counters after; one 8 Mbit/s data try per iface. Logs in am62l-evm/mcan/logs/. Run under the probe lock.
cd "$(dirname "$0")"; L=logs
B=$(ipconfig getifaddr en0); O="-4 -o BindAddress=$B -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8"
b() { ssh $O root@am62lxx-evm.local "$@"; }
for i in ${IFACES:-can0 main_mcan0 main_mcan1}; do  # udev renames can1, can2 to main_mcan0, main_mcan1 (20701000, 20711000); can0 is 20721000 = MCAN2
  {
  echo "== $i setup 1M/5M fd loopback $(date +%T)"
  b "ip link set $i down; ip link set $i type can bitrate 1000000 dbitrate 5000000 fd on loopback on && ip link set $i up && ip -d link show $i" 2>&1
  for r in 1 2 3; do
    echo "== $i run $r"
    b "python3 /root/cantest.py $i 8 20000 brs; python3 /root/cantest.py $i 64 20000 brs; python3 /root/cantest.py $i 64 20000" 2>&1
  done
  echo "== $i counters"; b "ip -s -d link show $i" 2>&1
  echo "== $i 8M data try"
  b "ip link set $i down; ip link set $i type can bitrate 1000000 dbitrate 8000000 fd on loopback on && ip link set $i up && ip -d link show $i | grep -E 'bitrate|state'; python3 /root/cantest.py $i 64 20000 brs; ip -s -d link show $i | grep -A1 -E 're-started|RX:|TX:'" 2>&1
  b "ip link set $i down" 2>&1
  } > $L/cantest-$i.txt
  echo "$i done $(date +%T)"
done
