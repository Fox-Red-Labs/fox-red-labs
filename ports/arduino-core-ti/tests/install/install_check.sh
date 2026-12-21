#!/bin/bash
# Install both board packages from a local index into a throwaway Arduino folder, then compile the test sketches.
# Nothing is published and the Arduino folder in your home directory is not touched.
#   ./install_check.sh            both platforms
#   ./install_check.sh mspm0      one platform (mspm0 or cc23x0)
# Needs arduino-cli, python3, and the TI installs named at the top of each platform.txt (override the paths with
# TI_SDK_MSPM0, TI_SDK_CC23X0 and TI_COMPILER). With arduino-lint on PATH, or ARDUINO_LINT set to it, the package
# index and the packed platform are linted in strict mode first; without it that step is reported as skipped.
# Exit 0 only when every step that ran passed. The last lines are one row per step.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; CORE="$HERE/../.."
PLATFORMS="${1:-mspm0 cc23x0}"
LINT="${ARDUINO_LINT:-$(command -v arduino-lint || true)}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/frl-arduino-install.XXXXXX")"
SERVER_PID=""
cleanup() { if [ -n "$SERVER_PID" ]; then kill "$SERVER_PID" 2>/dev/null; wait "$SERVER_PID" 2>/dev/null; fi; rm -rf "$WORK"; }
trap cleanup EXIT
export ARDUINO_DIRECTORIES_DATA="$WORK/data" ARDUINO_DIRECTORIES_DOWNLOADS="$WORK/downloads" ARDUINO_DIRECTORIES_USER="$WORK/user"
FAIL=0; ROWS=""
row() { ROWS="$ROWS$1 | $2 | $3"$'\n'; [ "$2" = FAIL ] && FAIL=1; return 0; }

PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
mkdir -p "$WORK/www"
python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$WORK/www" >"$WORK/server.log" 2>&1 &
SERVER_PID=$!
for i in 1 2 3 4 5 6 7 8 9 10; do curl -fsS -o /dev/null "http://127.0.0.1:$PORT/" 2>/dev/null && break; sleep 0.3; done

for P in $PLATFORMS; do
  case "$P" in
    mspm0)  FQBN=foxredlabs:mspm0:lp_mspm0g3507;   OUT="$CORE/out";        SDK="${TI_SDK_MSPM0:-}";  SK="$CORE/examples/Blink $CORE/examples/SerialEcho $CORE/tests/ApiCheck" ;;
    cc23x0) FQBN=foxredlabs:cc23x0:lp_em_cc2340r5; OUT="$CORE/out-cc23x0"; SDK="${TI_SDK_CC23X0:-}"; SK="$CORE/cc23x0/examples/Blink $CORE/cc23x0/examples/SerialEcho $CORE/cc23x0/tests/ApiCheck" ;;
    *) echo "unknown platform $P (mspm0 or cc23x0)"; exit 2 ;;
  esac
  for L in "$CORE/$P"/libraries/*/examples/*; do SK="$SK $L"; done
  URL="http://127.0.0.1:$PORT/$P"
  if ! PLATFORM="$P" BASE_URL="$URL" "$CORE/pack.sh" >"$WORK/pack-$P.log" 2>&1; then row "$P pack" FAIL "see pack.sh output"; cat "$WORK/pack-$P.log"; continue; fi
  row "$P pack" ok "$(tail -1 "$WORK/pack-$P.log" | sed 's/.*\///')"
  mkdir -p "$WORK/www/$P"; cp "$OUT"/*.tar.bz2 "$OUT/package_foxredlabs_index.json" "$WORK/www/$P/"
  INDEX="$URL/package_foxredlabs_index.json"

  if [ -n "$LINT" ]; then
    for T in "package-index $WORK/www/$P/package_foxredlabs_index.json" "platform $(ls -d "$OUT"/stage/*)"; do
      set -- $T
      if "$LINT" --project-type "$1" --compliance strict "$2" >"$WORK/lint.log" 2>&1; then
        row "$P lint $1" ok "$(grep -c WARNING "$WORK/lint.log" | tr -d ' ') warnings"
      else row "$P lint $1" FAIL "$(grep -E '^Linter results for projects?:' "$WORK/lint.log" | tail -1)"; grep -E 'ERROR|Rule' "$WORK/lint.log"; fi
    done
  else row "$P lint" skipped "arduino-lint not found"; fi

  if arduino-cli core update-index --additional-urls "$INDEX" >"$WORK/install.log" 2>&1 &&
     arduino-cli core install "${FQBN%:*}" --additional-urls "$INDEX" >>"$WORK/install.log" 2>&1; then
    row "$P install" ok "$(arduino-cli core list 2>/dev/null | awk -v id="${FQBN%:*}" '$1==id{print $1" "$2}')"
  else row "$P install" FAIL "arduino-cli core install"; tail -15 "$WORK/install.log"; continue; fi

  PROPS=""
  [ -n "$SDK" ] && PROPS="$PROPS --build-property ti.sdk.path=$SDK"
  [ -n "${TI_COMPILER:-}" ] && PROPS="$PROPS --build-property compiler.path=$TI_COMPILER"
  for S in $SK; do
    N="$(basename "$S")"
    if arduino-cli compile -b "$FQBN" $PROPS --build-path "$WORK/build/$P-$N" "$S" >"$WORK/compile.log" 2>&1; then
      row "$P compile $N" ok "$(grep -E '^Sketch uses' "$WORK/compile.log" | sed 's/Sketch uses //; s/ of program.*//')"
    else row "$P compile $N" FAIL "see output above"; tail -20 "$WORK/compile.log"; fi
  done
done
printf '%s' "$ROWS"
[ "$FAIL" = 0 ] && echo "OK" || echo "FAILED"
exit $FAIL
