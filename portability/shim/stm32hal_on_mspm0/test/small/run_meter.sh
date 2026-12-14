#!/bin/bash
set -uo pipefail
# Three runs each of the meter proof on the LP-MSPM0L1306: A (sleeping, 100 pulses/s), B100 and B1000 (generator interrupt counts the pulses). Needs PROBE, CONSOLE; images from build.sh.
HERE="$(cd "$(dirname "$0")/../.." && pwd)"; cd "$HERE"
for m in meter_a:meter_sleep meter_b100:meter_count100 meter_b1000:meter_count1000; do
  img=${m%%:*}; name=${m##*:}
  for n in 1 2 3; do BOARD=mspm0l1306 ./run.sh out/$img/$img.out logs/mspm0l1306/$name-run$n.log 30 > /dev/null || { echo "RUN FAILED: $img run $n (see the .flash next to the log)" >&2; exit 1; }; done
done
