#!/bin/sh
# On the board. Is MCAN enabled and is there a can0?
echo "== kernel config"; zcat /proc/config.gz 2>/dev/null | grep -E 'CONFIG_CAN(_|=)|CONFIG_CAN_M_CAN|CONFIG_CAN_DEV|CONFIG_CAN_RAW|CONFIG_CAN_NETLINK|CONFIG_CAN_J1939|CONFIG_CAN_ISOTP' 
echo "== modules"; modprobe can_raw 2>&1; modprobe can_dev 2>&1; modprobe m_can_platform 2>&1; modprobe m_can 2>&1; lsmod | grep -i can
echo "== device tree can nodes"
for d in $(find /proc/device-tree -type d \( -name 'can@*' -o -name 'mcan*' \) 2>/dev/null); do echo "$d status=$(tr -d '\0' < $d/status 2>/dev/null)"; done
echo "== dmesg"; dmesg | grep -i -E 'm_can|mcan|can[0-9]' | head -20
echo "== links"; ip -d link show type can 2>&1; ls /sys/class/net
echo "== tools"; which cangen candump cansend ip python3 2>&1; python3 -c 'import socket; print("AF_CAN", socket.AF_CAN)'
echo "== overlays available"; ls /boot/dtb/ti/*.dtbo 2>/dev/null | head -40; ls /boot/dtb/ti | grep -i -E 'can|am62l' | head
