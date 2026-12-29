#!/bin/sh
# mcan_limit.sh (on the board, after mcan_boot.sh): where the 8-byte BRS frame rate stops.
# can0 = MCAN2, internal loopback, 1 Mbit/s arbitration, 5 Mbit/s data, FD. 3 runs per case, 20000 frames.
# For each run: wall time, TX/RX packet deltas (ip -s link), the MCAN interrupt count delta (/proc/interrupts),
# and CPU busy time from /proc/stat (both A53 cores), so the cost per frame can be split into IRQs and CPU.
# Cases:
#   py8    cantest.py can0 8 20000 brs   (the run of 2026-12-21: Python, one send() per frame, RX socket)
#   gen8   cangen -g 0 -p 10 -n 20000 -L 8 -f -b  (C, one write() per frame, no RX socket open)
#   gen8rx the same with candump on can0 > /dev/null (C sender plus a C receiver)
#   py64   cantest.py can0 64 20000 brs  (control: the 64-byte case reached 93 % of the bus estimate)
# Prints one line per run: case run seconds tx rx irqs irq_per_frame cpu_busy_s frames_per_s
IF=${IF:-can0}; N=${N:-20000}
ip link set $IF down; ip link set $IF type can bitrate 1000000 dbitrate 5000000 fd on loopback on; ip link set $IF up
irqs() { grep -E "can|mcan" /proc/interrupts | awk '{s=0; for(i=2;i<=NF;i++) if ($i ~ /^[0-9]+$/) s+=$i; else break; t+=s} END{print t+0}'; }
pk() { ip -s link show $IF | awk '/RX:/{getline; rx=$2} /TX:/{getline; tx=$2} END{print tx, rx}'; }
busy() { awk '/^cpu /{print $2+$3+$4+$6+$7+$8}' /proc/stat; }
HZ=$(getconf CLK_TCK)
grep -E "can|mcan" /proc/interrupts | sed 's/^/# irq line: /'
run() { # case k cmd...
  c=$1; k=$2; shift 2
  set -- $(pk) $(irqs) $(busy); t0=$1; r0=$2; i0=$3; b0=$4
  s0=$(date +%s.%N)
  case $c in
    py8) python3 /root/cantest.py $IF 8 $N brs > /tmp/mcan_$c$k.json ;;
    py64) python3 /root/cantest.py $IF 64 $N brs > /tmp/mcan_$c$k.json ;;
    gen8) cangen $IF -g 0 -p 10 -n $N -L 8 -f -b -I 123 ;;
    gen8rx) candump $IF > /dev/null & D=$!; sleep 0.3; cangen $IF -g 0 -p 10 -n $N -L 8 -f -b -I 123; sleep 0.5; kill $D ;;
  esac
  s1=$(date +%s.%N)
  set -- $(pk) $(irqs) $(busy)
  awk -v c=$c -v k=$k -v s0=$s0 -v s1=$s1 -v t=$(( $1 - t0 )) -v r=$(( $2 - r0 )) -v i=$(( $3 - i0 )) -v b=$(( $4 - b0 )) -v hz=$HZ \
    'BEGIN{dt=s1-s0; printf "%s %d %.3f tx=%d rx=%d irqs=%d irq_per_frame=%.2f cpu_busy_s=%.2f of %.2f frames_per_s=%.0f\n", c, k, dt, t, r, i, (r? i/r : 0), b/hz, 2*dt, (dt? r/dt : 0)}'
  [ -f /tmp/mcan_$c$k.json ] && sed 's/"ip_stats".*//' /tmp/mcan_$c$k.json
}
for c in py8 gen8 gen8rx py64; do for k in 1 2 3; do run $c $k; done; done
ip -s -d link show $IF | grep -A1 -E "RX|TX|bus-errors" | head -8
