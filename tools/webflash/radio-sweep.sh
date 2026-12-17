#!/bin/bash
# Every demo the Digital Lab lists for a CC23xx or CC27xx kit, in headed Chrome on this Mac, one page visit per demo.
#   tools/webflash/radio-sweep.sh OUT_DIR BOARD_ID KIT USB_SERIAL PAGE_SERIAL
#   tools/webflash/radio-sweep.sh out cc2340r5 LP-EM-CC2340R5 <probe serial> PROBE027
# PAGE_SERIAL is the serial the probe shows the page (find it with --scenario scan); USB_SERIAL names the lock and the serial port.
# These writes erase the chip first, so the sweep takes a desktop backup (frl backup) before the first demo and restores it
# (frl restore) after the last. It stops before writing anything when the backup fails. Needs NODE_PATH as bench-sweep.sh does.
# Exit status 1 when a check failed or the board was not restored.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
[ $# -eq 5 ] || { sed -n 2,4p "$0"; exit 2; }
OUT="$1"; BOARD="$2"; KIT="$3"; USB="$4"; PAGE="$5"
[ -n "${NODE_PATH:-}" ] || { echo "set NODE_PATH (playwright-core, serialport, ws)"; exit 2; }
cd "$ROOT"; mkdir -p "$OUT"
python3 tools/frl/frl.py --json backup --board "$BOARD" --probe "$USB" > "$OUT/backup.json" 2> "$OUT/backup.log"
FOLDER="$(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d["data"].get("backup","") if d.get("ok") else "")' "$OUT/backup.json")"
[ -n "$FOLDER" ] || { echo "FAIL  $KIT: no backup, nothing written"; cut -c1-300 "$OUT/backup.json"; exit 1; }
echo "backup: $FOLDER"
defaults write com.google.Chrome WebHidAllowDevicesForUrls -array '<dict><key>devices</key><array><dict><key>vendor_id</key><integer>1105</integer><key>product_id</key><integer>48883</integer></dict></array><key>urls</key><array><string>http://127.0.0.1:8777</string></array></dict>'
python3 -m http.server 8777 --bind 127.0.0.1 --directory site > /dev/null 2>&1 &
SRV=$!
trap 'kill $SRV 2>/dev/null; defaults delete com.google.Chrome WebHidAllowDevicesForUrls 2>/dev/null' EXIT
sleep 2
visit() { python3 tools/frl/lock.py exec --serial "$USB" -- node tools/webflash/dlab-browser-run.mjs --probe "$PAGE" --usb "$USB" --scenario radio --kit "$KIT" --only "#$1" --out "$OUT/demo-$1" > "$OUT/demo-$1.log" 2>&1; }
BAD=0
visit 0                                    # lists the cards and writes nothing
N="$(grep -E "demos listed" "$OUT/demo-0.log" | awk -F' \\| ' '{print NF}')"
[ -n "$N" ] && [ "$N" -gt 0 ] || { echo "FAIL  $KIT: the page listed no demos"; grep -E "^(FAIL|page error)" "$OUT/demo-0.log" | cut -c1-300; N=0; BAD=1; }
for i in $(seq 1 "$N"); do
  visit "$i"
  grep -E "^(PASS|FAIL).*(Write it, page check|crashed|Flash it available)|^FAIL" "$OUT/demo-$i.log" | cut -c1-320
  grep -q -E "^FAIL" "$OUT/demo-$i.log" && BAD=1
done
python3 tools/frl/frl.py --json restore "$FOLDER" --probe "$USB" > "$OUT/restore.json" 2> "$OUT/restore.log"
python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(("PASS" if d.get("ok") else "FAIL") + "  put back: " + d.get("message","")[:300]); sys.exit(0 if d.get("ok") else 1)' "$OUT/restore.json" || BAD=1
exit $BAD
