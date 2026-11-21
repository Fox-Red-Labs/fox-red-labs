#!/bin/bash
# Every demo the Digital Lab lists, on each board named, in headed Chrome on this Mac; each board is put back afterwards.
#   tools/webflash/bench-sweep.sh OUT_DIR SERIAL:KIT [SERIAL:KIT ...]
#   tools/webflash/bench-sweep.sh out ML130001:LP-MSPM0L1306 MG020001:LP-MSPM0G5187
# Needs NODE_PATH with playwright-core, serialport and ws (see dlab-browser-run.mjs). It sets the Chrome WebHID policy for
# 127.0.0.1:8777, serves site/ there, takes each probe's lock, and removes the policy and the server when it ends.
# MSPM0 and MSPM33 boards only: the family scenario writes through the page and restores from the page. A radio board
# (CC23xx, CC27xx) erases its main flash first: use radio-sweep.sh for those. Exit status 1 when any check failed.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$1"; shift
[ -n "${NODE_PATH:-}" ] || { echo "set NODE_PATH (playwright-core, serialport, ws)"; exit 2; }
cd "$ROOT"
defaults write com.google.Chrome WebHidAllowDevicesForUrls -array '<dict><key>devices</key><array><dict><key>vendor_id</key><integer>1105</integer><key>product_id</key><integer>48883</integer></dict></array><key>urls</key><array><string>http://127.0.0.1:8777</string></array></dict>'
python3 -m http.server 8777 --bind 127.0.0.1 --directory site > /dev/null 2>&1 &
SRV=$!
trap 'kill $SRV 2>/dev/null; defaults delete com.google.Chrome WebHidAllowDevicesForUrls 2>/dev/null' EXIT
sleep 2
BAD=0
for pair in "$@"; do
  SER="${pair%%:*}"; KIT="${pair#*:}"; D="$OUT/$KIT-$SER"; mkdir -p "$D"
  echo "== $KIT ($SER)"
  python3 tools/frl/lock.py exec --serial "$SER" -- node tools/webflash/dlab-browser-run.mjs --probe "$SER" --scenario family --kit "$KIT" --out "$D" > "$D/run.log" 2>&1
  grep -E "^(PASS|FAIL|scenario)" "$D/run.log" | grep -E "Write it, page check|Put it back|^FAIL|crashed" | cut -c1-200
  grep -q -E "^FAIL" "$D/run.log" && BAD=1
  grep -q "Put it back restores" "$D/run.log" || { echo "FAIL  $KIT: no put back recorded"; BAD=1; }
done
exit $BAD
