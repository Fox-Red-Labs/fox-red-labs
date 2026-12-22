#!/bin/bash
# Run on the BeagleY-AI as root. Usage: hammer.sh N RUNS [STAGGER_S] [CLIP]
# Starts N decoders of a short clip RUNS times, simultaneously (or STAGGER_S apart). A decode that is not finished 20 s
# after the others is a wedge: it is reported with its D-state stack and the loop stops (nothing is killed).
N=$1; RUNS=$2; ST=${3:-0}; CLIP=${4:-$HOME/frl-gpu/clip60.mp4}
if [ ! -f $CLIP ]; then gst-launch-1.0 -q filesrc location=$HOME/frl-gpu/clip1080p30.mp4 ! qtdemux ! h264parse ! identity eos-after=60 ! h264parse ! mp4mux ! filesink location=$CLIP; fi
for r in $(seq 1 $RUNS); do
  for i in $(seq 1 $N); do
    gst-launch-1.0 -e -q filesrc location=$CLIP ! qtdemux ! h264parse ! v4l2h264dec ! fakesink sync=false >/tmp/h$i.err 2>&1 &
    [ "$ST" != 0 ] && sleep $ST
  done
  for t in $(seq 1 20); do pgrep -f "gst-launch-1.0 -e -q filesrc" >/dev/null || break; sleep 1; done
  LEFT=$(pgrep -f "gst-launch-1.0 -e -q filesrc")
  if [ -n "$LEFT" ]; then
    echo "WEDGE at iteration $r of $RUNS (N=$N stagger=$ST): $(echo $LEFT | wc -w) decoders not finished after 20 s"
    for p in $LEFT; do for t in /proc/$p/task/*; do st=$(awk '/State/{print $2}' $t/status); echo " $p $(cat $t/comm) $st"; [ $st = D ] && cat $t/stack; done; done
    dmesg | grep -v audit | tail -5; cat /proc/interrupts | grep vpu_irq
    exit 2
  fi
done
echo "NO WEDGE: $RUNS iterations of N=$N stagger=$ST"
