#!/bin/bash
# Host script. Usage: sweep.sh OUTDIR     (OUTDIR e.g. am62l-evm/ram-floor/logs)
# Sweeps mem= over SIZES, RUNS boots each, from the U-Boot prompt. No file on the SD card is edited:
# the kernel arguments are typed at U-Boot, so a plain reboot returns to the stock boot (nothing to restore).
. "${FRL_QUEUE:-$HOME/tmp/_agent/bench-queue}/am62l-evm/common.sh"
OUT=${1:?outdir}; mkdir -p "$OUT"
SIZES=${SIZES:-"256 128 96 64 48 32"}; RUNS=${RUNS:-3}; LOGINWAIT=${LOGINWAIT:-240}
# 0. baseline from the running stock boot (kept for the restore check and for the base command line)
python3 $T/sh.py "cat /proc/cmdline" "readlink -f /boot/Image" "ls -l /boot /boot/dtb/ti | head -40" "findmnt -n -o SOURCE /" "cat /proc/meminfo | head -3" "ls /run/media 2>/dev/null; mount | grep -E 'mmcblk1p1|mmcblk1p2'" > $OUT/00-stock.txt
CMDLINE=$(sed -n 1p $OUT/00-stock.txt | tr -d '\r')
KIMG=$(sed -n 2p $OUT/00-stock.txt | tr -d '\r')
ROOTSRC=$(grep -E '^/dev/mmcblk[0-9]p2' $OUT/00-stock.txt | head -1 | tr -d '\r'); MMCN=$(echo "$ROOTSRC" | sed -n 's#/dev/mmcblk\([0-9]\)p2#\1#p')
DTB=/boot/dtb/ti/k3-am62l3-evm.dtb
echo "cmdline=$CMDLINE kimg=$KIMG root=$ROOTSRC mmc=$MMCN" | tee $OUT/00-derived.txt
[ -n "$MMCN" ] && [ -n "$KIMG" ] || { echo "FAIL could not derive mmc device or kernel; stop, see 00-stock.txt"; exit 2; }
BASE=$(echo "$CMDLINE" | sed -E 's/ ?mem=[^ ]*//; s/ ?cma=[^ ]*//')
echo "$BASE" > $OUT/00-bootargs-base.txt
# Reboot route: ssh when the board answers (the console reboot did not take on 2026-12-21), else the console.
do_reboot() { local lg=$1; shift; IP=$(board_ip); if [ -n "$IP" ] && bssh true 2>/dev/null; then bssh 'sync; (sleep 1; reboot) >/dev/null 2>&1 &'; sleep 1; python3 $T/ub_reboot.py "$lg" --no-reboot "$@"; else console_reboot "$lg" "$@"; fi; }
# A hung boot: panic=10 makes a kernel panic reboot itself; else a console BREAK + SysRq b.
sysrq_b() { python3 - <<'PY'
import os,termios,time,struct,fcntl
fd=os.open('/dev/cu.usbserial-072518103640',os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
termios.tcsendbreak(fd,0); time.sleep(0.2); os.write(fd,b'b'); time.sleep(0.5); os.close(fd)
PY
}
for M in $SIZES; do
  CMA=8M; [ $M -ge 128 ] && CMA=64M
  for r in $(seq 1 $RUNS); do
    L=$OUT/mem${M}-run$r
    echo "=== mem=${M}M cma=$CMA run $r $(date +%T)" | tee -a $OUT/summary.txt
    do_reboot $L.boot.log \
      --cmd "setenv bootargs $BASE mem=${M}M cma=$CMA panic=10" \
      --boot "load mmc $MMCN:2 \${loadaddr} $KIMG" \
      --boot "load mmc $MMCN:2 \${fdtaddr} $DTB" \
      --boot "booti \${loadaddr} - \${fdtaddr}" --wait-login $LOGINWAIT > $L.ub.txt 2>&1
    rc=$?
    # seconds from the booti line to the login prompt, from ub_reboot's own stamps
    T0=$(sed -n 's/^\[ *\([0-9.]*\)s\] booting.*/\1/p' $L.ub.txt | tail -1); T1=$(sed -n 's/^\[ *\([0-9.]*\)s\] login prompt seen.*/\1/p' $L.ub.txt | tail -1)
    if [ $rc -eq 0 ] && [ -n "$T0" ] && [ -n "$T1" ]; then
      LT=$(python3 -c "print(round($T1-$T0,1))")
      sleep 8
      TMO=60 python3 $T/sh.py "free -m" "head -3 /proc/meminfo" "dmesg | grep -i -E 'Memory:|out of memory|oom-kill|CMA' | head" "cat /proc/uptime" "cat /proc/cmdline" "systemctl is-system-running 2>&1" "ps | wc -l" > $L.after.txt 2>&1
      echo "mem=${M} run=$r BOOTS login_s=$LT" | tee -a $OUT/summary.txt
    else
      echo "mem=${M} run=$r NO-LOGIN rc=$rc (last console lines in $L.boot.log)" | tee -a $OUT/summary.txt
      tail -c 600 $L.boot.log | tr -d '\r' >> $OUT/summary.txt; echo >> $OUT/summary.txt
      # recover: remote reset, then stock boot
      # panic=10 reboots a panicked kernel by itself; if no login comes, BREAK + SysRq b, then a remote reset if RUN is set
      python3 $T/ub_reboot.py $L.recover.log --no-reboot --log-only 90 >> $L.ub.txt 2>&1 || { sysrq_b; python3 $T/ub_reboot.py $L.recover.log --no-reboot --log-only 150 >> $L.ub.txt 2>&1; } || { [ -n "$RUN" ] && bash $T/reset.sh >/dev/null 2>&1; python3 $T/ub_reboot.py $L.recover.log --no-reboot --log-only 150 >> $L.ub.txt 2>&1; } || { echo "NEEDS YOU: board hung at mem=${M}M and the remote reset did not bring it back; unplug and replug J17"; exit 3; }
      # once a size fails twice, skip its remaining runs (stuck-loop guard)
      [ $r -ge 2 ] && grep -c "mem=${M} run=[0-9] NO-LOGIN" $OUT/summary.txt | grep -q '^2$' && break
    fi
  done
done
# 9. restore check: stock boot
IP=$(board_ip); bssh 'sync; (sleep 1; reboot) >/dev/null 2>&1 &'; sleep 1; python3 $T/ub_reboot.py $OUT/99-restore.boot.log --no-reboot --log-only 300; sleep 5
python3 $T/sh.py "cat /proc/cmdline" "free -m" > $OUT/99-restore.txt
grep -q 'mem=' $OUT/99-restore.txt && { echo "FAIL stock boot still has mem="; exit 4; } ; echo "restored: stock cmdline, no mem="
