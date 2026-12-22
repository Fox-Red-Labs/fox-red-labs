# Mac-side driver: one case at a time, hang handling per job.md (SIGINT by PID, 6 s, reboot, log hung)
. $HOME/tmp/_agent/bench-queue/beagley-ai/common.sh
W=$B/wave5-limits
CASES="enc1-h264-1088p enc1-h265-1088p enc1-h264-720p enc1-h264-480p enc2-h264-1088p enc1dec1-1088p enc1dec1-h265enc-h264dec enc1dec2-1088p"
for r in 1 2 3; do
  LOG=$W/logs/mixed-run-$r.log
  echo "### run $r $(date -u +%FT%TZ)" >> $LOG
  for c in $CASES; do
    cool_wait 58 >/dev/null
    echo "## case $c temp $(temp_c)" >> $LOG
    bssh "ONLY=$c sh /root/mixed.sh run" >> $LOG 2>&1
    left=$(bssh 'pgrep -x gst-launch-1.0 | tr "\n" " "')
    dstate=$(bssh 'ps -eo stat,comm | grep -c "^D"')
    if [ -n "$left" ] || [ "$dstate" != "0" ]; then
      echo "HUNG case=$c run=$r gst_pids=[$left] D-state=$dstate" >> $LOG
      bssh 'dmesg | grep -i wave5 | tail -4 | cut -c1-160' >> $LOG
      for p in $left; do bssh "kill -INT $p"; done; sleep 6
      echo "HUNG case=$c run=$r still alive: $(bssh 'pgrep -x gst-launch-1.0 | tr "\n" " "')" >> $LOG
      reboot_board >> $LOG 2>&1; sleep 25
      echo "$(date -u +%FT%TZ) hang case=$c run=$r" >> $W/logs/mixed-events.log
    fi
  done
done
echo ALLDONE >> $W/logs/mixed-events.log
