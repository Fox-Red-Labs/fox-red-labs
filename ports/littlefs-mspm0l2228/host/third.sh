#!/bin/bash
# Third job: format image once, then the power-loss image, a 200-reset mixed run and a 100-reset mid-write run, each with a byte trace.
# PROBE_SERIAL=<serial> bash host/third.sh
set -e
cd "$(dirname "$0")/.."; R=../..
for m in format powerloss; do bash build.sh $m > logs/build-$m.txt 2>&1; done
bash $R/mspm0l2228/bench/dsflash.sh out/format/littlefs-format.out > logs/flash-format3.log 2>&1
python3 host/reset_read.py "$PROBE_SERIAL" 3 > logs/format-console3.txt
bash $R/mspm0l2228/bench/dsflash.sh out/powerloss/littlefs-powerloss.out > logs/flash-powerloss3.log 2>&1
python3 host/powerloss.py --a 100 --b 100 --gap 1.0 --probe "$PROBE_SERIAL" --log logs/powerloss-mixed.log --trace logs/trace-mixed.txt > /dev/null 2>&1 || true
python3 host/powerloss.py --a 100 --b 0 --gap 1.0 --probe "$PROBE_SERIAL" --log logs/powerloss-midwrite.log --trace logs/trace-midwrite.txt > /dev/null 2>&1 || true
