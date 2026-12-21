#!/bin/bash
# Build the files a public Arduino package index would serve: one index with both platforms, and the two archives.
#   ./release.sh            writes dist/ (BASE_URL defaults to https://foxredlabs.dev/arduino)
#   ./release.sh --verify   also proves dist/ installs: serves it on 127.0.0.1 with the URLs pointed there, installs
#                           both platforms into a throwaway Arduino folder and compiles Blink on each
# Nothing is uploaded. dist/ is the exact content of BASE_URL; hosting it is a separate, approved step.
# The index lists no tools: the TI SDK and TI Arm Clang are installed by the user (README, Install).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
BASE_URL="${BASE_URL:-https://foxredlabs.dev/arduino}"
DIST="$HERE/dist"
rm -rf "$DIST"; mkdir -p "$DIST"
for P in mspm0 cc23x0; do
  OUT="$HERE/out"; [ "$P" = mspm0 ] || OUT="$HERE/out-$P"
  PLATFORM="$P" BASE_URL="$BASE_URL" "$HERE/pack.sh" >/dev/null
  cp "$OUT"/*.tar.bz2 "$DIST/"
done
python3 - "$HERE" "$DIST" <<'PY'
import json, sys
here, dist = sys.argv[1:3]
a = json.load(open(here + "/out/package_foxredlabs_index.json"))
b = json.load(open(here + "/out-cc23x0/package_foxredlabs_index.json"))
pkg = a["packages"][0]
pkg["platforms"] += b["packages"][0]["platforms"]
pkg["email"] = "hello@foxredlabs.dev"
json.dump(a, open(dist + "/package_foxredlabs_index.json", "w"), indent=2)
open(dist + "/package_foxredlabs_index.json", "a").write("\n")
for p in pkg["platforms"]:
    print(p["architecture"], p["version"], p["url"], p["size"], p["checksum"])
PY
( cd "$DIST" && shasum -a 256 *.tar.bz2 package_foxredlabs_index.json > SHA256SUMS )
[ "${1:-}" = "--verify" ] || exit 0

WORK="$(mktemp -d "${TMPDIR:-/tmp}/frl-arduino-release.XXXXXX")"; SERVER_PID=""
cleanup() { if [ -n "$SERVER_PID" ]; then kill "$SERVER_PID" 2>/dev/null; wait "$SERVER_PID" 2>/dev/null; fi; rm -rf "$WORK"; }
trap cleanup EXIT
export ARDUINO_DIRECTORIES_DATA="$WORK/data" ARDUINO_DIRECTORIES_DOWNLOADS="$WORK/downloads" ARDUINO_DIRECTORIES_USER="$WORK/user"
PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
mkdir -p "$WORK/www"; cp "$DIST"/*.tar.bz2 "$WORK/www/"
sed "s|$BASE_URL|http://127.0.0.1:$PORT|g" "$DIST/package_foxredlabs_index.json" > "$WORK/www/package_foxredlabs_index.json"
python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$WORK/www" >/dev/null 2>&1 &
SERVER_PID=$!
for i in 1 2 3 4 5 6 7 8 9 10; do curl -fsS -o /dev/null "http://127.0.0.1:$PORT/" 2>/dev/null && break; sleep 0.3; done
INDEX="http://127.0.0.1:$PORT/package_foxredlabs_index.json"
LINT="${ARDUINO_LINT:-$(command -v arduino-lint || true)}"
if [ -n "$LINT" ]; then "$LINT" --project-type package-index --compliance strict "$WORK/www/package_foxredlabs_index.json" | grep -E '^Linter results'; else echo "lint skipped: arduino-lint not found"; fi
arduino-cli core update-index --additional-urls "$INDEX" >/dev/null
arduino-cli core install foxredlabs:mspm0 foxredlabs:cc23x0 --additional-urls "$INDEX" >/dev/null
arduino-cli core list | awk 'NR>1 && NF>1{print "installed", $1, $2}'
arduino-cli compile -b foxredlabs:mspm0:lp_mspm0g3507 --build-path "$WORK/b1" "$HERE/examples/Blink" | grep -E '^Sketch uses'
arduino-cli compile -b foxredlabs:cc23x0:lp_em_cc2340r5 --build-path "$WORK/b2" "$HERE/cc23x0/examples/Blink" | grep -E '^Sketch uses'
echo "OK"
