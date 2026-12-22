#!/bin/sh
# Run on the BeagleY-AI as root: sh mixed.sh prep | run.   Written without touching the board; check clip names with `ls /opt/edgeai-test-data/videos` first.
V=/opt/edgeai-test-data/videos
mkdir -p /root/nv12
R1=/root/nv12/v1088.nv12; R2=/root/nv12/v720.nv12; R3=/root/nv12/v480.nv12
DEC=${DEC:-$V/video0_1920_1088.h264}            # falls back to the .h265 clip if the .h264 one is absent
[ -f "$DEC" ] || DEC=$V/video0_1920_1088.h265
case "$DEC" in *.h265) DP="h265parse ! v4l2h265dec";; *) DP="h264parse ! v4l2h264dec";; esac
case "$1" in
prep)
  ls -l $V | head -20
  gst-launch-1.0 -q filesrc location=$V/video0_1920_1088.h265 ! h265parse ! v4l2h265dec ! video/x-raw,format=NV12 ! filesink location=$R1
  gst-launch-1.0 -q filesrc location=$R1 ! rawvideoparse width=1920 height=1088 format=nv12 framerate=30/1 ! videoscale n-threads=4 ! video/x-raw,width=1280,height=720 ! filesink location=$R2
  gst-launch-1.0 -q filesrc location=$R1 ! rawvideoparse width=1920 height=1088 format=nv12 framerate=30/1 ! videoscale n-threads=4 ! video/x-raw,width=640,height=480 ! filesink location=$R3
  ls -l /root/nv12/*.nv12; cat $R1 $R2 $R3 > /dev/null; dmesg | tail -5 ;;
run)
  enc() { # name codec file w h  (writes /tmp/res.$1)
    s=$(date +%s.%N); timeout 120 gst-launch-1.0 -q filesrc location=$3 ! rawvideoparse width=$4 height=$5 format=nv12 framerate=30/1 colorimetry=bt709 ! v4l2$2enc ! fakesink sync=false >/tmp/err.$1 2>&1; rc=$?
    e=$(date +%s.%N); n=$(( $(stat -c %s $3) / ($4*$5*3/2) ))
    echo "RESULT $1 frames=$n wall=$(echo "$e-$s" | bc -l | cut -c1-6) fps=$(echo "$n/($e-$s)" | bc -l | cut -c1-6) rc=$rc" >/tmp/res.$1; }
  dec() { # name  (clip frames 300 assumed; reads frame count from the log line below)
    s=$(date +%s.%N); timeout 120 gst-launch-1.0 -q filesrc location=$DEC ! $DP ! fakesink sync=false >/tmp/err.$1 2>&1; rc=$?
    e=$(date +%s.%N); echo "RESULT $1 frames=300 wall=$(echo "$e-$s" | bc -l | cut -c1-6) fps=$(echo "300/($e-$s)" | bc -l | cut -c1-6) rc=$rc" >/tmp/res.$1; }
  want() { [ -z "$ONLY" ] || [ "$ONLY" = "$1" ]; }   # ONLY=<case> runs one case
  warm() { cat $1 > /dev/null; }   # raw files do not all stay in page cache after a reboot; read them before the timed command
  show() { cat /tmp/res.$1 2>/dev/null || echo "RESULT $1 MISSING (hung?)"; rm -f /tmp/res.$1; }
  chk() { echo "# $1: D-state $(ps -eo stat,comm | grep -c '^D') ; wave5 errors in dmesg: $(dmesg | grep -ci 'wave5.*error') ; temp $(( $(cat /sys/class/thermal/thermal_zone0/temp) / 1000 ))"; sleep 3; }
  echo "# $(date -Iseconds) clip=$DEC"
  want enc1-h264-1088p && { warm $R1; enc a h264 $R1 1920 1088; show a; chk enc1-h264-1088p; }
  want enc1-h265-1088p && { warm $R1; enc a h265 $R1 1920 1088; show a; chk enc1-h265-1088p; }
  want enc1-h264-720p && { warm $R2; enc a h264 $R2 1280 720;  show a; chk enc1-h264-720p; }
  want enc1-h264-480p && { warm $R3; enc a h264 $R3 640 480;   show a; chk enc1-h264-480p; }
  want enc2-h264-1088p && { warm $R1; enc a h264 $R1 1920 1088 & sleep 1; enc b h264 $R1 1920 1088 & wait; show a; show b; chk enc2-h264-1088p; }
  want enc1dec1-1088p && { warm $R1; dec d & sleep 1; enc a h264 $R1 1920 1088 & wait; show d; show a; chk enc1dec1-1088p; }
  want enc1dec1-h265enc-h264dec && { warm $R1; dec d & sleep 1; enc a h265 $R1 1920 1088 & wait; show d; show a; chk enc1dec1-h265enc-h264dec; }
  want enc1dec2-1088p && { warm $R1; dec d & sleep 1; dec e & sleep 1; enc a h264 $R1 1920 1088 & wait; show d; show e; show a; chk enc1dec2-1088p; };;
*) echo "usage: sh mixed.sh prep|run" ;;
esac
