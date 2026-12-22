#!/bin/bash
# Mac side. Runs the whole 05-crypto-trng measurement on the AM62L EVM over ssh (mDNS name; the eth1 MAC, and so the
# DHCP address, changes at every boot). Logs into am62l-evm/crypto/logs/. A tcrypt pass that oopses the kernel gets
# a `systemctl reboot` and the run goes on.
cd "$(dirname "$0")"; O=logs; mkdir -p $O
SSHO="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=6 -o LogLevel=ERROR -o BatchMode=yes"
H=${H:-am62lxx-evm.local}
B=$(ipconfig getifaddr en0 2>/dev/null); [ -n "$B" ] && SSHO="$SSHO -4 -o BindAddress=$B"  # en0 and en9 share the subnet; bind to en0
b() { ssh $SSHO root@$H "$@"; }
waitlinux() { local t0=$(date +%s); sleep 8; until b true 2>/dev/null; do [ $(( $(date +%s)-t0 )) -ge 180 ] && { echo "NEEDS YOU: J17 power cycle (no Linux 180 s)"; exit 1; }; sleep 3; done; echo "# linux after $(( $(date +%s)-t0 )) s"; }
breboot() { b 'sync; systemctl reboot' 2>/dev/null; sleep 5; waitlinux; }
push() { scp $SSHO tc.sh rngtest.py probe.sh root@$H:/root/ 2>/dev/null; }
tc() {  # mode tag
  local f=/root/tc-$2-$1.txt; b "rm -f $f; nohup sh /root/tc.sh $1 1 $2 >/dev/null 2>&1 &"; local t0=$(date +%s)
  until b "test -f $f" 2>/dev/null; do [ $(( $(date +%s)-t0 )) -ge 900 ] && { echo "# $2-$1 no result in 900 s"; breboot; push; return 1; }; sleep 10; done
  scp $SSHO root@$H:$f $O/tcrypt-$2-$1.txt; echo "# $2-$1 done in $(( $(date +%s)-t0 )) s, oops=$(grep -c Oops $O/tcrypt-$2-$1.txt)"
  grep -q Oops $O/tcrypt-$2-$1.txt && { breboot; push; }; return 0
}
echo "# resume after the J17 power cycle $(date) (dthev2 mode 404 not rerun: it oopses; dthev2 mode 211 pass 3 was cut by a reboot from another job)"; push
tc 211 dthev2-r3
b 'rmmod dthev2 && echo dthev2 unloaded; awk "/^driver/{print \$3}" /proc/crypto | grep -c dthev2'
for r in 1 2 3; do for m in 500 211 404; do tc $m ce-r$r; done; done
b 'modprobe dthev2; lsmod | grep dthev2'
for r in 1 2 3; do echo "== openssl run $r"; b 'for sz in 16384 4096; do openssl speed -evp aes-128-cbc -bytes $sz -seconds 5; openssl speed -evp aes-128-gcm -bytes $sz -seconds 5; openssl speed -evp sha256 -bytes $sz -seconds 5; done; openssl speed -multi 2 -evp aes-128-gcm -bytes 16384 -seconds 5; openssl speed -multi 2 -evp sha256 -bytes 16384 -seconds 5' 2>&1 | grep -vE '^Doing|^version|^built|^options|^compiler|^CPUINFO|^The .numbers' ; done > $O/openssl.txt
for r in 1 2 3; do echo "== hwrng run $r"; b 'cat /sys/class/misc/hw_random/rng_current; echo entropy_before $(cat /proc/sys/kernel/random/entropy_avail); dd if=/dev/hwrng of=/dev/null bs=4096 count=256 2>&1 | tail -1; python3 /root/rngtest.py 30; cat /dev/hwrng | rngtest -c 1000 2>&1 | grep -E "successes|failures|Monobit|Poker|Runs|Long run|input channel speed|Program run time"; echo entropy_after $(cat /proc/sys/kernel/random/entropy_avail)'; done > $O/hwrng.txt 2>&1
echo "# end $(date)"
