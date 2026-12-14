#!/bin/bash
# Builds every sample this experiment names, one at a time, on Zephyr v4.5.0 (z450) and main (zmain).
# Full builds link and report flash and RAM; PROBE=1 builds only answer "does the app compile for this board's devicetree".
# Output: logs/build-summary.txt.
cd "$(dirname "$0")"
b() { echo "== $*" >> logs/build-summary.txt; ./build.sh "$@" >> logs/build-summary.txt 2>&1; }
p() { echo "== PROBE $*" >> logs/build-summary.txt; PROBE=1 ./build.sh "$@" >> logs/build-summary.txt 2>&1; }
p z450 samples/basic/blinky blinky-450
p z450 samples/drivers/adc/adc_dt adc-450
p z450 samples/basic/fade_led pwm-450
p z450 samples/drivers/counter/alarm counter-450
p z450 samples/drivers/crc crc-450
b zmain samples/hello_world hello-main
b zmain samples/basic/blinky blinky-main
b zmain samples/synchronization sync-main
b zmain samples/drivers/crc crc-main
p zmain samples/drivers/adc/adc_dt adc-main
p zmain samples/basic/fade_led pwm-main
p zmain samples/drivers/counter/alarm counter-main
echo ALLDONE >> logs/build-summary.txt
