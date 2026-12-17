#!/bin/bash
# Flash each CMSIS-NN unit-test image (smallest first) and run it 3 times. Usage: run_cmsisnn_all.sh <out dir> <probe serial> <console port> [python]
# Start sequence that held for every write on 2026-12-08: DSLite flash WITHOUT reset flags (-r, -u), then xds110reset toggle.
# DSLite sometimes times out on a write ("Memory write failed"); the write is retried up to 3 times and counts only with "verification successful".
OUT="$1"; P="$2"; PORT="$3"; PY="${4:-python3}"; HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
DSL="$(python3 "$REPO/tools/frl/toolpath.py" dslite)"; XR="$(dirname "$(dirname "$(dirname "$DSL")")")/common/uscif/xds110/xds110reset"
CCXML="$(mktemp -d)/b.ccxml"; sed "s/{SERIAL}/$P/" "$REPO/tools/frl/ccxml/am13e230_xds110.ccxml" > "$CCXML"
mkdir -p "$HERE/../logs/cmsisnn"
for g in $(for d in "$OUT"/cmsisnn-*/; do n=$(basename $d); echo "$(grep -o 'flash_used=[0-9]*' $d/size.txt | cut -d= -f2) ${n#cmsisnn-}"; done | sort -n | cut -d' ' -f2); do
  img="$OUT/cmsisnn-$g/cmsisnn-$g.out"; pass=0
  for attempt in 1 2 3; do   # a silent first run (seen once, 2026-12-08: the image on the chip was not the one written) writes the image again
    ok=0
    for t in 1 2 3; do "$DSL" flash -c "$CCXML" -f -v "$img" 2>&1 | grep -q "verification successful" && { ok=1; break; }; done
    [ $ok = 1 ] || { echo "$g: WRITE FAILED 3 times"; break; }
    "$XR" -a toggle -d 100 -s "$P"; sleep 1.5
    if $PY "$HERE/run_utest.py" --port "$PORT" --kind unity --runs 1 --timeout 60 --log "$HERE/../logs/cmsisnn/$g.txt" > /dev/null; then pass=1; break; fi
    echo "$g: first run silent or failed (attempt $attempt)"
  done
  [ $pass = 1 ] || continue
  $PY "$HERE/run_utest.py" --port "$PORT" --kind unity --runs 3 --timeout 180 --log "$HERE/../logs/cmsisnn/$g.txt" | sed "s/^/$g: /"
done
  [ $ok = 1 ] || { echo "$g: WRITE FAILED 3 times"; continue; }
  "$XR" -a toggle -d 100 -s "$P"; sleep 1.5
  $PY "$HERE/run_utest.py" --port "$PORT" --kind unity --runs 3 --timeout 180 --log "$HERE/../logs/cmsisnn/$g.txt" | sed "s/^/$g: /"
done
