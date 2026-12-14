#!/bin/bash
# Second set of runs on a small board: GPIO_IOToggle (pin read), LPTIM_PulseCounter (1000 pulses a second from the event fabric), IWDG_Reset with the scripted button, and
# (L1306 only) test/selftest_clock.c. Three runs each. Same arguments as run_st_small_all.sh.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"; B="$1"; P="$2"; CON="$3"; S="${B#mspm0}"; export BOARD="$B" PROBE="$P" CONSOLE="$CON"
OCD="$(cd "$(dirname "$(python3 "$HERE/../../../tools/frl/toolpath.py" openocd)")/.." && pwd)"; PIN=0; [ "$B" = mspm0c1104 ] && PIN=22
cd "$HERE"
for n in 1 2 3; do
  ./run.sh out/st_gpio_iotoggle-$S/st_gpio_iotoggle-$S.out logs/$B/st_gpio_iotoggle-run$n.log 1 > /dev/null || { echo "RUN FAILED (see the .flash next to the log)" >&2; exit 1; }; python3 examples/pin_sample.py "$OCD" "$P" $PIN logs/$B/st_gpio_iotoggle-run$n.pin.log
  BAUD=115200 PARITY=N ./run.sh out/st_lptim_pulsecounter-$S/st_lptim_pulsecounter-$S.out logs/$B/st_lptim_pulsecounter-run$n.log 24 > /dev/null || { echo "RUN FAILED (see the .flash next to the log)" >&2; exit 1; }
  BAUD=115200 PARITY=N ./run.sh out/st_iwdg_pb-$S/st_iwdg_pb-$S.out logs/$B/st_iwdg_reset-run$n.log 24 > /dev/null || { echo "RUN FAILED (see the .flash next to the log)" >&2; exit 1; }
  if [ "$B" = mspm0l1306 ]; then BAUD=115200 PARITY=N ./run.sh out/selftest_clock_$B/selftest_clock_$B.out logs/$B/selftest_clock-run$n.log 30 > /dev/null || { echo "RUN FAILED (see the .flash next to the log)" >&2; exit 1; }; fi
done
