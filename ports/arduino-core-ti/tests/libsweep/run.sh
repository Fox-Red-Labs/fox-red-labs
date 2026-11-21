#!/bin/bash
# Compile one example of each of 25 widely used Arduino libraries against a board package, unmodified, and print PASS or FAIL.
#   tests/libsweep/run.sh mspm0     (foxredlabs:mspm0:lp_mspm0g3507)
#   tests/libsweep/run.sh cc23x0    (foxredlabs:cc23x0:lp_em_cc2340r5)
# Libraries come from Arduino Library Manager into a throwaway user folder (ARDUINO_DIRECTORIES_USER), versions in libs.txt.
set -u
H="$(cd "$(dirname "$0")" && pwd)"
case "${1:-mspm0}" in
  mspm0) FQBN=foxredlabs:mspm0:lp_mspm0g3507;;
  cc23x0) FQBN=foxredlabs:cc23x0:lp_em_cc2340r5;;
  *) echo "usage: run.sh mspm0|cc23x0"; exit 2;;
esac
W="${SWEEP_DIR:-${TMPDIR:-/tmp}/libsweep-$1}"; mkdir -p "$W/user/libraries" "$W/log"
export ARDUINO_DIRECTORIES_USER="$W/user"
while IFS='|' read -r name ver ex; do
  [ -z "$name" ] && continue
  arduino-cli lib install "$name${ver:+@$ver}" >/dev/null 2>&1
done < "$H/libs.txt"
L="$W/user/libraries"
while IFS='|' read -r name ver ex; do
  [ -z "$name" ] && continue
  case "$ex" in /*) sk="$ex";; tests/*|examples/*) sk="$H/../../$ex";; *) sk="$(dirname "$(find "$L"/$ex -maxdepth 4 \( -name '*.ino' -o -name '*.pde' \) 2>/dev/null | head -1)")";; esac
  if arduino-cli compile -b "$FQBN" --build-path "$W/bld/$name" "$sk" > "$W/log/$name.log" 2>&1; then echo "PASS|$name"; else echo "FAIL|$name|$(grep -m1 -E 'error' "$W/log/$name.log" | sed 's#.*/##' | cut -c1-150)"; fi
done < "$H/libs.txt"
