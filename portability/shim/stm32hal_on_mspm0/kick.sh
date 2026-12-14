#!/bin/bash
# Kick the tires: the quick regression gate for the STM32 HAL layer on one board, about 3 minutes with the builds and the flashes.
# Runs, in order, the self-test (does each call do its job), the busy-system image (several features at once, one ST clock change in the middle; a failing
# combination is narrowed by examples/run_busy.sh) and the robustness pass (wrong arguments, boundaries, repeat loops, interrupts inside blocking calls).
# Prints one PASS or FAIL line per stage with its seconds and the total; exit status 1 when any stage fails. Back the board up first (frl backup).
#   kick.sh <board>        boards: mspm0g3519 mspm0g5187 mspm0l2228 (PROBE and CONSOLE from the environment, or looked up)
#   env: OUT=<build folder> (default: a fresh temporary folder), KICK_LOGS=<log folder> (default logs/<board>), KICK_TAG=<log name prefix> (default kick)
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"; . "$HERE/runlib.sh"
export BOARD="${1:?board: mspm0g3519, mspm0g5187 or mspm0l2228}"; . "$HERE/examples/kick_env.sh" "$BOARD" || exit 2
[ -n "${FRL_LOCK_HELD:-}" ] || exec python3 "$REPO/tools/frl/lock.py" exec --serial "$PROBE" -- "$0" "$@"
LOGD="${KICK_LOGS:-$HERE/logs/$BOARD}"; TAG="${KICK_TAG:-kick}"; mkdir -p "$LOGD"
MADE=""; [ -n "${OUT:-}" ] || { OUT="$(mktemp -d "${TMPDIR:-/tmp}/fr-kick.XXXXXX")"; MADE=1; }; export OUT
SUM="$LOGD/$TAG.log"; : > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
case "$BOARD" in mspm0g5187) ST_SECS=34;; *) ST_SECS=19;; esac
T0=$(date +%s); BAD=0
b() { ( build_or_die "$@" >/dev/null ) 2>>"$LOGD/$TAG-build.err" || return 1; }      # build_or_die exits its own subshell on failure
: > "$LOGD/$TAG-build.err"
b selftest "$SYSCFG" "$HERE/test/selftest.c" -DUSE_HAL_DRIVER & P1=$!
b system_busy "$SYSCFG" "$HERE/test/system_busy.c" -DUSE_HAL_DRIVER -DFR_SPI_INTERNAL_LOOPBACK & P2=$!
wait $P1; R1=$?; wait $P2; R2=$?
FR_STACK=1024 b kick_tires "$SYSCFG" "$HERE/test/kick_tires.c" -DUSE_HAL_DRIVER -DFR_SPI_INTERNAL_LOOPBACK; R3=$?
python3 "$HERE/check_claims.py" "$BOARD" > "$LOGD/$TAG-claims.txt" 2>&1 || { say "FAIL claims: $(grep CLASH "$LOGD/$TAG-claims.txt" | head -2 | tr '\n' ' ')"; BAD=1; }
say "builds: $(( $(date +%s) - T0 )) s (selftest $R1, busy $R2, tires $R3; 0 is built)"
[ $R1 -ne 0 ] || [ $R2 -ne 0 ] || [ $R3 -ne 0 ] && { say "FAIL build: see $LOGD/$TAG-build.err"; exit 2; }
stage() {   # <name> <seconds-start> <ok:0|1> <detail>
  local s=$(( $(date +%s) - $2 )); if [ "$3" = 0 ]; then say "PASS $1 (${s} s) $4"; else say "FAIL $1 (${s} s) $4"; BAD=1; fi
}
nofail() { ! after_flash "$1" | LC_ALL=C grep -aqE " FAIL( |$)|hardfault FAIL"; }   # only this image's lines: the capture opens before the flash, and the image that was on the board may have printed a FAIL of its own
# 1. self-test
S=$(date +%s); LOG="$LOGD/$TAG-selftest.log"
"$HERE/run.sh" "$OUT/selftest/selftest.out" "$LOG" "$ST_SECS" > /dev/null 2>&1; RC=$?
if [ $RC -ne 0 ]; then stage selftest "$S" 1 "flash or run failed (status $RC), see $LOG.flash"
else CK="$(python3 "$HERE/check_selftest.py" --require-count "$LOG" 2>&1)"; RCK=$?; nofail "$LOG"; NF=$?
  stage selftest "$S" $(( RCK || NF )) "$(echo "$CK" | sed -E 's/^.*: //' | cut -c1-200)"; fi
# 2. busy-system image (flashes itself; narrows a failure down)
S=$(date +%s); BL="$LOGD/$TAG-busy"; mkdir -p "$BL"
KICK_PREBUILT=1 "$HERE/examples/run_busy.sh" "$BOARD" "$BL" > "$BL/summary.txt" 2>&1; RB=$?
stage busy "$S" $RB "$(grep -a -E '^BUSY FAIL|^busy, all features' "$BL/summary.txt" | head -2 | tr '\n' ' ' | cut -c1-220)"
[ $RB -ne 0 ] && grep -a -E '^  |^BUSY|^re-runs' "$BL/summary.txt" | while read -r l; do say "     $l"; done
cp "$BL/busy-all.log" "$LOGD/$TAG-busy-all.log" 2>/dev/null
cp "$BL/busy-all.log.flash" "$LOGD/$TAG-busy-all.log.flash" 2>/dev/null
[ $RB -eq 0 ] && rm -rf "$BL"      # a passing run keeps the one log; a failing run keeps every narrowing log
# 3. robustness pass
S=$(date +%s); LOG="$LOGD/$TAG-tires.log"
"$HERE/run.sh" "$OUT/kick_tires/kick_tires.out" "$LOG" 15 > /dev/null 2>&1; RC=$?
if [ $RC -ne 0 ]; then stage tires "$S" 1 "flash or run failed (status $RC), see $LOG.flash"
else CK="$(python3 "$HERE/check_selftest.py" --require-count "$LOG" 2>&1)"; RCK=$?; nofail "$LOG"; NF=$?
  stage tires "$S" $(( RCK || NF )) "$(echo "$CK" | sed -E 's/^.*: //' | cut -c1-200)"; grep -a -E " FAIL " "$LOG" | sed -E 's/^\[ *[0-9.]+\] //' | cut -c1-260 | while read -r l; do say "     $l"; done; fi
say "total $(( $(date +%s) - T0 )) s; $([ $BAD = 0 ] && echo 'all stages pass' || echo 'FAILED')"
[ -n "$MADE" ] && rm -rf "$OUT"      # the images of a run in a temporary folder are not kept
exit $BAD
