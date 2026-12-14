#!/bin/bash
# Host tests for the drop detector: plain cc and python3, no board, no SDK. Run from anywhere: bash mspm0g5187/drop-detector/tests/run.sh
set -euo pipefail
cd "$(dirname "$0")"; D=$(cd .. && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
CF="-Wall -Wextra -Werror"
# 1. core state machine and flash journal, with power cuts at every word
cc $CF -o "$T/host" host_test.c ../core/dd_core.c ../core/dd_store.c
"$T/host" | tee "$T/host.out"; grep -q "HOST OK" "$T/host.out"
# 2. capture-frame builder and CAP line parser
cc $CF -I../capture -o "$T/parse" parse_test.c ../capture/dd_capture.c; "$T/parse"
# 3. the C gate and the Python replay gate print the same events on simulated traces, and the CRC and parser checks
(cd "$D/replay" && PYTHONDONTWRITEBYTECODE=1 python3 -m unittest test_replay_gate -q)
# 4. the two recorded drop traces replayed through the gate: events must equal the committed ones
for R in run1 run2; do
  python3 -I ../replay/replay_gate.py ../traces/$R.bin --out "$T/$R" --height-in "$([ $R = run1 ] && echo 33 || echo 12)" > "$T/$R.txt"
  python3 -I - "$T/$R/$R-events.json" ../traces/$R-events.json <<'PY'
import json, sys
a, b = (json.load(open(p)) for p in sys.argv[1:3])
for k in ("samples", "bad_frames", "arms_ms", "events"):
    assert a[k] == b[k], "replayed %s differ from the committed ones" % k
print("events match:", sys.argv[2].split("/")[-1])
PY
done
echo "ALL DROP DETECTOR HOST TESTS OK"
