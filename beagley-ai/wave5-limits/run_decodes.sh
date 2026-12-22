#!/bin/bash
# Usage: run_decodes.sh N [clip]. Starts N simultaneous decodes of the clip (v4l2h264dec, fakesink, no clock), waits, prints one line per stream.
# Real-time check: a stream keeps up when frames / wall seconds >= 30.
N=$1; CLIP=${2:-clip1080p30.mp4}; FR=${FRAMES:-900}
T0=$(cat /sys/class/thermal/thermal_zone0/temp)
S=$(date +%s.%N)
for i in $(seq 1 $N); do
  ( s=$(date +%s.%N); gst-launch-1.0 -q filesrc location=$CLIP ! qtdemux ! h264parse ! v4l2h264dec ! fakesink sync=false >/tmp/dec$i.err 2>&1; rc=$?
    e=$(date +%s.%N); echo "STREAM,$N,$i,$rc,$(echo "$FR/($e-$s)" | bc -l | cut -c1-7)" ) &
done
wait
E=$(date +%s.%N)
echo "SUMMARY,$N,wall_s=$(echo "$E-$S" | bc -l | cut -c1-6),temp_start=$T0,temp_end=$(cat /sys/class/thermal/thermal_zone0/temp),dmesg_wave5_errors=$(dmesg | tail -50 | grep -c -i -E 'wave5.*(error|fail)')"
