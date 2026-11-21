#!/bin/sh
# One load-map run on the BeagleY-AI: Pop the Bubbles on the TV with the camera, timed frame by frame, while sample.py
# and c7xload record where the work lands. Runs on the board, from /root/frl/loadmap.
#
#   run.sh LABEL [SECONDS] [PLACEMENT]
#
# PLACEMENT: none      the scheduler decides (what the menu does today)
#            pin       the draw process and all its threads on core 3, the camera-and-model process on core 2
#            own       the draw loop's main thread alone on core 3, the camera-and-model main thread alone on core 2,
#                      both processes' helper threads (GStreamer, OpenCV, pipe reader) on cores 0 and 1
#            ownhouse  as own, and every other task and interrupt that can move goes to cores 0 and 1
#            (set GOVERNOR=ondemand or NOC7X=1 in the environment to change the clock policy or skip the C7x load reader)
# The menu and the TV watcher are stopped for the run and started again after it. Live camera pictures are never saved.
L=$1; S=${2:-180}; P=${3:-none}
W=/root/frl/loadmap; O=$W/out/$L; G=/root/gamestream/camgames/pop-the-bubbles
[ -n "$L" ] || { echo "usage: run.sh LABEL [SECONDS] [PLACEMENT]"; exit 2; }
mkdir -p $O; cd $W || exit 1
GOV=/sys/devices/system/cpu/cpufreq/policy0/scaling_governor
G0=$(cat $GOV 2>/dev/null); [ -n "$G0" ] && echo ${GOVERNOR:-performance} > $GOV      # one clock for every run; put back at the end
[ -x /root/gamestream/hub/dsp-ondemand.sh ] && sh /root/gamestream/hub/dsp-ondemand.sh start     # cores off at boot on this card: start them
[ -x $W/c7xload ] || g++ -O2 -DSOC_J722S -DTARGET_CPU=A53 -DTARGET_OS=LINUX -I/usr/include/processor_sdk/vision_apps \
  -I/usr/include/processor_sdk/app_utils c7xload.cpp -o c7xload -ltivision_apps 2> $W/c7xload.build.log
{
  date -u +%FT%TZ; uname -r; cat /proc/cmdline
  for r in /sys/class/remoteproc/remoteproc*; do echo "$(cat $r/name) $(cat $r/state)"; done
  echo "governor $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null) khz $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq 2>/dev/null)"
  echo "fan pwm $(cat /sys/class/hwmon/hwmon*/pwm1 2>/dev/null) isolated $(cat /sys/devices/system/cpu/isolated)"
  echo "placement $P seconds $S"
} > $O/conditions.txt
systemctl stop hdmi-watch tv-hub 2>/dev/null
n=0; while docker exec moonlight pgrep -f launcher.py >/dev/null 2>&1 && [ $n -lt 20 ]; do sleep 0.5; n=$((n+1)); done
sleep 3
export POSE_MODEL=/opt/model_zoo/ONR-KD-7060-human-pose-yolox-s-640x640 SOC=j722s
python3 $W/frame_run.py $G $O/frames.csv --pose tidl --cam auto --display gst --size 960x540 --seconds $((S + 30)) ${BUBBLES_ARGS} > $O/game.log 2>&1 &
GP=$!
python3 /root/gamestream/hub/homekey.py > /dev/null 2>&1 &
HK=$!
sleep 20                                            # the model loads and the first frames settle
kill -0 $GP 2>/dev/null || { echo "game did not stay up"; tail -5 $O/game.log; kill $HK; systemctl start tv-hub hdmi-watch; exit 1; }
# The camera-and-model process: the game's child with the most CPU time (the other child is Python's resource tracker).
CH=$(for c in $(pgrep -P $GP); do echo "$(awk '{print $14+$15}' /proc/$c/stat) $c"; done | sort -n | tail -1 | cut -d" " -f2)
echo "game $GP child $CH" >> $O/conditions.txt
others() { for t in /proc/$1/task/*; do t=${t##*/}; [ $t = $1 ] || taskset -pc $2 $t > /dev/null 2>&1; done; }
case $P in
  pin)                                              # each process whole on one core
    taskset -a -pc 3 $GP > /dev/null; taskset -a -pc 2 $CH > /dev/null ;;
  own|ownhouse)                                     # each heavy thread alone on a core, helper threads on cores 0 and 1
    taskset -pc 3 $GP > /dev/null; others $GP 0-1
    taskset -pc 2 $CH > /dev/null; others $CH 0-1
    if [ $P = ownhouse ]; then
      systemctl stop irqbalanced 2>/dev/null
      for p in /proc/[0-9]*; do p=${p##*/}; [ $p = $GP ] || [ $p = $CH ] || taskset -a -pc 0-1 $p > /dev/null 2>&1; done
      for i in /proc/irq/[0-9]*; do echo 0-1 > $i/smp_affinity_list 2>/dev/null; done
    fi ;;
esac
taskset -pc $GP >> $O/conditions.txt; taskset -pc $CH >> $O/conditions.txt
date +%s.%N > $O/t-sample-start
# Heat cut-off: no heatsink on this board, and HDMI and Ethernet dropped at 85 to 88 C before. Stop the game at 87 C.
( while kill -0 $GP 2>/dev/null; do for z in /sys/class/thermal/thermal_zone*/temp; do [ $(cat $z) -ge ${HOT:-87000} ] && { echo "heat cut-off at $(cat $z)" >> $O/conditions.txt; touch $W/out/HOT; kill $GP; }; done; sleep 2; done ) &
[ -n "$NOC7X" ] || ./c7xload $S > $O/c7x.log 2>&1 &
python3 $W/sample.py $S $O/sample.jsonl 'frame_run\.py|multiprocessing|homekey|aplay'
wait $GP
kill $HK 2>/dev/null
[ -n "$G0" ] && echo $G0 > $GOV
if [ $P = ownhouse ]; then
  for p in /proc/[0-9]*; do taskset -a -pc 0-3 ${p##*/} > /dev/null 2>&1; done
  for i in /proc/irq/[0-9]*; do echo 0-3 > $i/smp_affinity_list 2>/dev/null; done
  systemctl start irqbalanced 2>/dev/null
fi
dmesg | tail -5 > $O/dmesg-tail.txt
systemctl start tv-hub hdmi-watch 2>/dev/null
echo "done $L: $(wc -l < $O/frames.csv) frames, $(wc -l < $O/sample.jsonl) samples, $(tail -1 $O/game.log)"
