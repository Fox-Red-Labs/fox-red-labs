#!/bin/bash
# Three board runs of speedtest1 (size 1, test sets cte and star, then fp, which runs out of memory) on the SPEED=1 image. Run from the repo root.
for i in 1 2 3; do ${PY:-python3} ports/sqlite/host/speedtest_run.py ports/sqlite/out-speed/sqlite.out ports/sqlite/logs/speedtest1-board-run$i.txt "1 cte" "1 star" "1 fp"; done
