#!/bin/bash
# Usage: ./run_all.sh  (on the board, after make_clip.sh). 3 runs of N = 1 2 4 6 8 10 12 simultaneous decodes of a 409-frame 1080p30 clip.
cd "$(dirname "$0")"; export FRAMES=409
for N in 1 2 4 6 8 10 12; do for r in 1 2 3; do
  while [ "$(cat /sys/class/thermal/thermal_zone0/temp)" -gt 55000 ]; do sleep 5; done
  echo "RUN,$N,$r"; ./run_decodes.sh $N clip1080p30.mp4
done; done
