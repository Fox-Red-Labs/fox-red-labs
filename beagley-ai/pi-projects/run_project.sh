#!/bin/bash
# Mac side. Usage: run_project.sh <name>
# Copies scripts/lib.sh and scripts/<name>.sh to the board, runs it under the shared heavy-work lock,
# runs health/<name>.sh from this Mac when the board says READY_FOR_HEALTH, then collects the log.
set -u
cd "$(dirname "$0")"; n=$1; D=/root/frl-pi
ssh beagley "mkdir -p $D; rm -f $D/$n.log $D/$n.done"
scp -q scripts/lib.sh scripts/$n.sh beagley:$D/
cat > /tmp/frl-wrap-$n.sh <<WRAP
#!/bin/bash
cd $D
echo "# \$(date -Iseconds) disk_used_MB_before=\$(df -m / | awk 'NR==2{print \$3}') system_used_MB_before=\$(free -m | awk '/Mem/{print \$3}')"
flock /run/frl-heavy.lock bash $n.sh
echo "EXIT=\$?"
echo "# \$(date -Iseconds) disk_used_MB_after=\$(df -m / | awk 'NR==2{print \$3}') system_used_MB_after=\$(free -m | awk '/Mem/{print \$3}')"
touch $D/$n.done
WRAP
scp -q /tmp/frl-wrap-$n.sh beagley:$D/wrap-$n.sh; rm -f /tmp/frl-wrap-$n.sh
ssh beagley "nohup bash $D/wrap-$n.sh > $D/$n.log 2>&1 < /dev/null &"
hs=0
for i in $(seq 1 1500); do
  sleep 4
  out=$(ssh beagley "cat $D/$n.log; ls $D/$n.done 2>/dev/null" 2>/dev/null)
  if [ $hs = 0 ] && echo "$out" | grep -q READY_FOR_HEALTH; then
    hs=1
    { echo "# health check from the Mac at $(date -Iseconds)"; BOARD_IP=$BOARD_IP bash health/$n.sh; echo "HEALTH_EXIT=$?"; } > logs/$n-health.log 2>&1
    cat logs/$n-health.log
    ssh beagley "touch /tmp/frl-health-done"
  fi
  echo "$out" | grep -q "$D/$n.done" && break
done
ssh beagley "cat $D/$n.log" > logs/$n.log
cat logs/$n.log
