#!/bin/bash
# Build, write and run suite_check once for each width rung (rungs.sh). The recommended rung is "default".
#   PROBE=<probe serial> bash host/run_rungs.sh   -> logs/rungs-summary.txt, logs/rung-<name>-suite_check.txt
# The Unity source is the patched copy (PATCH=1) in every rung.
HERE="$(cd "$(dirname "$0")/.." && pwd)"; cd "$HERE" || exit 2
S=logs/rungs-summary.txt; : > $S
for r in auto-widths int-width-32 long-width-64 ptr-width-16 no-64 no-double double-float; do
  echo "== rung $r: sed '$(bash rungs.sh $r)' on board/unity_config.h" | tee -a $S
  PATCH=1 RUNG=$r SUITE=suite_check PROBE="${PROBE:?set PROBE}" RUNS=1 bash flash_run.sh logs/rung-$r- 2>&1 | grep -E "BUILD|flash_words|REFUSED|verifyBinaryProgram|NO END" | tee -a $S
  [ -f logs/rung-$r-1-suite_check-$r.txt ] && { mv logs/rung-$r-1-suite_check-$r.txt logs/rung-$r-suite_check.txt; grep -E "^#SIZE (UNITY_|sizeof_UNITY)" logs/rung-$r-suite_check.txt | tr '\n' ' ' | tee -a $S; echo | tee -a $S; python3 host/names_report.py logs/rung-$r-suite_check.txt | tee -a $S; }
done
