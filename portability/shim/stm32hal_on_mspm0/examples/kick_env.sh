# Sourced by the kick-the-tires runners: sets PROBE, CONSOLE and SYSCFG for a board (PROBE and CONSOLE may come from the environment).
# usage: . kick_env.sh <board>
_b="$1"; _here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"; _repo="$(cd "$_here/../../.." && pwd)"
case "$_b" in
  mspm0g3519|mspm0g5187|mspm0l2228) SYSCFG="$_here/boards/$_b/selftest.syscfg";;
  mspm0g3507) SYSCFG="$_here/test/selftest.syscfg";;   # the LP-MSPM0G3507 has no boards/ folder: its build (build.sh, frl port, ccs_export.py) uses test/selftest.syscfg
  *) echo "kick: board $_b has no kick tier yet (mspm0g3507, mspm0g3519, mspm0g5187, mspm0l2228)" >&2; return 2;;
esac
if [ -z "${PROBE:-}" ]; then   # the board's entry in tools/bench/boards.json, else the probe frl identifies as this board
  PROBE="$(python3 - "$_repo/tools/bench/boards.json" "$_b" <<'PY'
import json, sys
print(json.load(open(sys.argv[1])).get(sys.argv[2], {}).get("probe", ""))
PY
)"
  if [ -z "$PROBE" ]; then
    for _s in $(python3 "$_repo/tools/frl/frl.py" detect 2>/dev/null | awk '/^  [A-Z0-9]+ /{print $1}'); do
      python3 "$_repo/tools/frl/frl.py" identify --board "$_b" --probe "$_s" 2>&1 | grep -q "^OK: probe" && { PROBE="$_s"; break; }
    done
  fi
fi
[ -n "$PROBE" ] || { echo "kick: no probe found for $_b; set PROBE" >&2; return 2; }
CONSOLE="${CONSOLE:-/dev/cu.usbmodem${PROBE}1}"
export PROBE CONSOLE SYSCFG BOARD="$_b"
