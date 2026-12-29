#!/bin/bash
# Run from a clean notebook checkout on the lab host. No config writes or reset.
set -euo pipefail
[[ $# == 2 || $# == 3 ]] && [[ "$1" == --once || "$1" == --paired || ( ( "$1" == --styles || "$1" == --watch ) && $# == 3 ) ]] || {
  echo "usage: bash run.sh --once|--paired NEW_OUTPUT_FOLDER [FIRST_SPIN_STACK]" >&2
  echo "       bash run.sh --styles|--watch NEW_OUTPUT_FOLDER FIRST_SPIN_STACK" >&2
  exit 2
}
root=$(git rev-parse --show-toplevel)
d=am62l-evm/tools/ina228
p=portability/parts
files=("$d/context.py" "$d/read.c" "$d/run.sh" "$p"/ina228/{ina228.c,ina228.h,ina228_contract.h} "$p/port/part_port.h")
if [[ $# == 3 ]]; then
  stack=$(cd "$3" && pwd)
  files+=("$d/bind.py" "$p/ina228/contract.json")
fi
out=$2
capture=readings
if [[ "$1" == --styles ]]; then capture=transactions; fi
mkdir -m 700 "$out"
out=$(cd "$out" && pwd)
cd "$root"
git diff --quiet HEAD -- "${files[@]}" || { echo "commit the probe sources first" >&2; exit 2; }
rev=$(git rev-parse HEAD)
echo "$rev" > "$out/revision"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
git archive "$rev" -- "${files[@]}" | tar xf - -C "$tmp"
(cd "$tmp" && shasum -a 256 "${files[@]}") > "$out/inputs.sha256"
if [[ $# == 3 ]]; then
  python3 -B "$tmp/$d/bind.py" "$stack" --source-rev "$rev" > "$out/rails.h"
  cp "$out/rails.h" "$tmp/$d/rails.h"
  (cd "$out" && shasum -a 256 rails.h > rails.sha256)
fi
# Use a known, independently identified board host. No password prompt or forced I2C ownership.
host=am62lxx-evm.local
expected=none
if [[ $# == 3 ]]; then expected=$(cut -d' ' -f1 "$out/rails.sha256"); fi
remote="mode=$1
expected=$expected
"'set -eu
test "$(hostname)" = am62lxx-evm
grep -aq "Texas Instruments AM62L3 Evaluation Module" /proc/device-tree/model
test -c /dev/i2c-1
command -v fuser >/dev/null
if fuser /dev/i2c-1 >/dev/null 2>&1; then echo "bus in use" >&2; exit 1; fi
tmp=$(mktemp -d /tmp/rail.XXXXXXXX)
trap "rm -rf -- $tmp" EXIT
cd "$tmp"
tar xf -
p=portability/parts
flags=""
if test "$expected" != none; then
  echo "$expected  am62l-evm/tools/ina228/rails.h" | sha256sum -c - >/dev/null
  flags="-DBOUND"
  sha256sum am62l-evm/tools/ina228/rails.h >&2
fi
gcc $flags -O2 -Wall -Wextra -Werror -std=c99 -I$p/ina228 -I$p/port am62l-evm/tools/ina228/read.c $p/ina228/ina228.c -lm -o read
{ date -u; uname -rm; gcc -dumpfullversion; sha256sum read; cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor; } >&2
timeout 30 ./read "$mode"
# Snapshot after the timed loop. Missing Python or sysfs must not erase a capture.
python3 -I -B am62l-evm/tools/ina228/context.py >&2 2>/dev/null || echo "rail_context=unavailable" >&2
'
COPYFILE_DISABLE=1 tar cf - -C "$tmp" am62l-evm portability |
  python3 -B tools/frl/lock.py exec --serial PROBE029 --op ina228-observe -- \
  ssh -4 -T -o BatchMode=yes -o ForwardAgent=no -o StrictHostKeyChecking=yes \
    -o ConnectTimeout=6 -o UserKnownHostsFile="${LAB_KNOWN_HOSTS:-$HOME/.ssh/known_hosts}" \
    root@"$host" "$remote" > "$out/$capture.csv" 2> "$out/session.txt"
if [[ $# == 3 ]]; then
  grep -Fq "$(cut -d' ' -f1 "$out/rails.sha256")  am62l-evm/tools/ina228/rails.h" "$out/session.txt"
  binding=$(awk -F'"' '/^#define BINDING /{print $2}' "$out/rails.h")
  grep -Fq "binding=$binding " "$out/session.txt"
fi
(cd "$out" && shasum -a 256 "$capture.csv" > "$capture.sha256")
