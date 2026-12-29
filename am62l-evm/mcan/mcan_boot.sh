#!/bin/bash
# Mac side. One boot of the SD Linux with TI's MCAN overlay (k3-am62l3-evm-mcan.dtbo, on the card) applied in U-Boot. The
# card's boot files are not changed: the next plain reboot comes back with the stock device tree. Run under the probe lock:
#   python3 tools/frl/lock.py exec --serial PROBE029 --op mcan -- bash am62l-evm/mcan/mcan_boot.sh
# Kernel, cmdline and root partition come from the running Linux (cat /proc/cmdline, readlink -f /boot/Image, findmnt /).
cd "$(dirname "$0")/../.."
T=am62l-evm/tools; L=am62l-evm/mcan/logs; mkdir -p $L
B=$(ipconfig getifaddr en0); O="-4 -o BindAddress=$B -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8"
H=am62lxx-evm.local
CMDLINE=$(ssh $O root@$H 'cat /proc/cmdline'); KIMG=$(ssh $O root@$H 'readlink -f /boot/Image'); ROOTDEV=$(ssh $O root@$H 'findmnt -n -o SOURCE /')
[ -n "$CMDLINE" ] && [ -n "$KIMG" ] || { echo "no Linux ssh at $H"; exit 1; }
MMCN=${ROOTDEV#/dev/mmcblk}; MMCN=${MMCN%%p*}
echo "# cmdline: $CMDLINE"; echo "# kernel: $KIMG on mmc $MMCN:2"
ssh $O root@$H 'sync; systemctl reboot' 2>/dev/null
python3 $T/ub_reboot.py $L/mcan-boot.log --no-reboot --autoboot-timeout 120 \
  --cmd "printenv loadaddr fdtaddr overlayaddr" \
  --cmd "setenv bootargs $CMDLINE" \
  --boot "load mmc $MMCN:2 \${loadaddr} $KIMG" \
  --boot "load mmc $MMCN:2 \${fdtaddr} /boot/dtb/ti/k3-am62l3-evm.dtb" \
  --boot "load mmc $MMCN:2 0x89000000 /boot/dtb/ti/k3-am62l3-evm-mcan.dtbo" \
  --boot "fdt addr \${fdtaddr}; fdt resize 8192; fdt apply 0x89000000" \
  --boot "booti \${loadaddr} - \${fdtaddr}" --wait-login 240
rc=$?; echo "# ub_reboot rc=$rc"
t0=$(date +%s); until ssh $O root@$H true 2>/dev/null; do [ $(( $(date +%s)-t0 )) -ge 180 ] && { echo "NEEDS YOU: J17 power cycle (no Linux ssh 180 s after the overlay boot)"; exit 3; }; sleep 3; done
ssh $O root@$H 'ip -d link show type can; dmesg | grep -i -E "m_can|mcan|can[0-9]" | head -20; ls /sys/class/net' > $L/after-overlay.txt 2>&1
cat $L/after-overlay.txt
