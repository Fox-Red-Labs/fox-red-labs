#!/bin/bash
# run.sh with a retry for the intermittent "FRL-E033 ... DSLite could not write" (cc2755p10/FAQ.md): when frl flash fails and its output shows DSLite's refused first write
# (Error -2130 at 0x0, nothing written), the same flash is tried again, up to $TRIES (default 8) times. Any other failure stops at once. Each failed attempt's flash log is
# kept as <log>.flashfail<N>. Same arguments and environment as run.sh. Exit status: 0 only when a flash reached "OK: programmed and read back".
set -u -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; LOG="$2"
for n in $(seq 1 "${TRIES:-8}"); do
  "$HERE/run.sh" "$@" > /dev/null 2>&1; rc=$?
  if [ "$rc" = 0 ] && grep -q "programmed and read back" "$LOG.flash"; then echo "flash ok on try $n"; exit 0; fi
  mv "$LOG.flash" "$LOG.flashfail$n" 2>/dev/null; echo "try $n: flash exit $rc: $(tail -3 "$LOG.flashfail$n" | head -1 | cut -c1-90)"
  mv "$LOG" "$LOG.capfail$n" 2>/dev/null
  grep -q "FRL-E033" "$LOG.flashfail$n" || exit "$rc"
done
exit 1
