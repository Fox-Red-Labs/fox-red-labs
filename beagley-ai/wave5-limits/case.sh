#!/bin/bash
# Run on the BeagleY-AI as root. Usage: case.sh a|b|c [N]   (N decoders, default 2)
# SIG=KILL|TERM|INT (default INT) picks the first signal for b and c.
# a: N decoders to EOS, no kill.  b: 1 decoder, killed at ~3 s (SIGINT, 5 s wait, then SIGKILL).
# c: N decoders, the first killed at ~3 s the same way.  Prints one summary line; a wedge is reported, never cleared.
CASE=$1; N=${2:-2}; CLIP=${CLIP:-$HOME/frl-gpu/clip1080p30.mp4}; FR=409
T0=$(cat /sys/class/thermal/thermal_zone0/temp); S=$(date +%s.%N)
D0=$(dmesg | wc -l)
[ $CASE = b ] && N=1
PIDS=()
for i in $(seq 1 $N); do
  ( s=$(date +%s.%N); gst-launch-1.0 -e -q filesrc location=$CLIP ! qtdemux ! h264parse ! v4l2h264dec ! fakesink sync=false >/tmp/dec$i.err 2>&1; rc=$?
    e=$(date +%s.%N); echo "STREAM $i rc=$rc fps=$(echo "$FR/($e-$s)" | bc -l | cut -c1-6)" >/tmp/stream$i.res ) &
  PIDS+=($!)
done
rm -f /tmp/stream*.res 2>/dev/null
sleep 0.5
if [ $CASE = b ] || [ $CASE = c ]; then
  sleep 3
  GP=$(pgrep -f "gst-launch-1.0 -e -q filesrc" | head -1)
  echo "kill target pid $GP: SIG${SIG:-INT}"; kill -${SIG:-INT} $GP; sleep 5
  if kill -0 $GP 2>/dev/null; then echo "still alive after SIGINT: SIGKILL"; kill -KILL $GP; sleep 3
    kill -0 $GP 2>/dev/null && echo "pid $GP survives SIGKILL state=$(awk '/State/{print $2}' /proc/$GP/status)"; fi
fi
# wait up to 90 s for the rest
for t in $(seq 1 90); do pgrep -f "gst-launch-1.0 -e -q filesrc" >/dev/null || break; sleep 1; done
E=$(date +%s.%N)
LEFT=$(pgrep -f "gst-launch-1.0 -e -q filesrc")
for p in $LEFT; do echo "STUCK pid $p state=$(awk '/State/{print $2}' /proc/$p/status)"; for t in /proc/$p/task/*; do st=$(awk '/State/{print $2}' $t/status); [ "$st" = D ] && { echo "  D thread $t: $(cat $t/comm)"; cat $t/stack 2>/dev/null; }; done; done
sleep 1; cat /tmp/stream*.res 2>/dev/null
echo "CASE $CASE N=$N wall=$(echo "$E-$S"|bc -l|cut -c1-6) temp=$T0->$(cat /sys/class/thermal/thermal_zone0/temp) wave5_use=$(lsmod|awk '/^wave5/{print $3}') stuck=$(echo $LEFT|wc -w)"
dmesg | tail -n +$((D0+1)) | grep -v audit
