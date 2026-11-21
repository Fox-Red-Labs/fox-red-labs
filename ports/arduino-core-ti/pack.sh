#!/bin/bash
# Build the board-package archive and its package index.
#   ./pack.sh                      writes out/foxredlabs-mspm0-<version>.tar.bz2 and out/package_foxredlabs_index.json
#   BASE_URL=https://host/path ./pack.sh   URL the index will point the CLI at (default http://127.0.0.1:8765)
#   PLATFORM=cc23x0 ./pack.sh      the CC2340R5 platform instead (default mspm0); writes out-cc23x0/ so the mspm0 output stays
# Test it without publishing: python3 -m http.server 8765 --directory out, then
#   arduino-cli core install foxredlabs:mspm0 --additional-urls http://127.0.0.1:8765/package_foxredlabs_index.json
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
API="$HERE/../../third-party/arduino/ArduinoCore-API"
BASE_URL="${BASE_URL:-http://127.0.0.1:8765}"
PLATFORM="${PLATFORM:-mspm0}"
INDEX_IN="$HERE/package_index.json.in"; OUT="$HERE/out"
if [ "$PLATFORM" != mspm0 ]; then INDEX_IN="$HERE/package_index.$PLATFORM.json.in"; OUT="$HERE/out-$PLATFORM"; fi
VER=$(sed -n 's/^version=//p' "$HERE/$PLATFORM/platform.txt")
STAGE="$OUT/stage/$PLATFORM-$VER"
rm -rf "$OUT"; mkdir -p "$STAGE"
cp -R "$HERE/$PLATFORM/." "$STAGE/"
# the unmodified ArduinoCore-API goes in the core folder as api/
mkdir -p "$STAGE/cores/ti/api"
cp -R "$API/api/." "$STAGE/cores/ti/api/"
rm -f "$STAGE/cores/ti/api/CanMsg.cpp" "$STAGE/cores/ti/api/CanMsgRingbuffer.cpp" "$STAGE/cores/ti/api/PluggableUSB.cpp"
cp "$API/LICENSE" "$STAGE/cores/ti/api/LICENSE" 2>/dev/null || true
ARCHIVE="foxredlabs-$PLATFORM-$VER.tar.bz2"
( cd "$OUT/stage" && tar cjf "../$ARCHIVE" "$PLATFORM-$VER" )
SUM=$(shasum -a 256 "$OUT/$ARCHIVE" | cut -d' ' -f1)
SIZE=$(wc -c < "$OUT/$ARCHIVE" | tr -d ' ')
python3 - "$HERE" "$OUT" "$VER" "$ARCHIVE" "$SUM" "$SIZE" "$BASE_URL" "$INDEX_IN" <<'PY'
import json, sys
here, out, ver, archive, s, size, base, index_in = sys.argv[1:9]
idx = json.load(open(index_in))
p = idx["packages"][0]["platforms"][0]
p.update(version=ver, url=base + "/" + archive, archiveFileName=archive, checksum="SHA-256:" + s, size=size)
json.dump(idx, open(out + "/package_foxredlabs_index.json", "w"), indent=2)
PY
echo "$OUT/$ARCHIVE  $SIZE bytes  sha256 $SUM"
