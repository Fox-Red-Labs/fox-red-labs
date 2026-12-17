#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Negative check, host only. Makes one NONMAIN region programmable in each of three temporary
# copies of the target files (never the real ones) and shows tools/check_targets.py fails for each. Exit 0 only when
# all three mutated copies fail and the unmutated control passes.
# Usage: negative_check.sh
set -u
HERE=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mutate() { # <file name> <region name> <dest dir>
  mkdir -p "$3"
  cp "$HERE"/targets/*.yaml "$3"/
  python3 -I - "$3/$1" "$2" <<'PY'
import re, sys
p, region = sys.argv[1:3]
t = open(p).read()
new, n = re.subn(r"- !Generic\n    name: %s\n" % re.escape(region), "- !Nvm\n    name: %s\n" % region, t, count=1)
assert n == 1, "region not found: " + region
# make it writable too: drop the write:false / execute:false access block of that region
i = new.index("name: %s\n" % region)
j = new.index("\n  - ", i) if "\n  - " in new[i:] else len(new)
blk = new[i:j].replace("    access:\n      write: false\n      execute: false\n", "")
open(p, "w").write(new[:i] + blk + new[j:])
PY
}
rc=0
echo "== control: real files, expect RESULT OK =="
python3 -I "$HERE/tools/check_targets.py" "$HERE/targets" | tail -1 || rc=1
for spec in "MSPM33C321A_Series.yaml NonMain_B0" "MSPM33C321A_Series.yaml NonMain_B0_S" "AM13E230X_Series.yaml NonMain"; do
  set -- $spec
  D="$T/$1.$2"
  mutate "$1" "$2" "$D"
  echo
  echo "== $1: region $2 made programmable (temporary copy), expect FAILED =="
  out=$(python3 -I "$HERE/tools/check_targets.py" "$D")
  st=$?
  echo "$out" | grep -E '^(FAIL|RESULT)'
  if [ $st -eq 0 ]; then echo "NEGATIVE CHECK BROKEN: $1 $2 still passes"; rc=1; fi
done
echo
[ $rc -eq 0 ] && echo "NEGATIVE CHECK OK: all three mutated copies fail, the real files pass" || echo "NEGATIVE CHECK NOT OK"
exit $rc
