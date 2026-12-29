#!/bin/bash
# Write an image to the LP-MSPM33C321A with DSLite and check for its success lines; retries up to 4 times (the first DSLite call after a long pause has failed silently).
#   DSLITE=<path to DSLite> host/flash.sh <image.out> <probe serial>
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../../.." && pwd)"
IMG="$1"; SER="$2"; DS="${DSLITE:?set DSLITE to the DSLite binary (ccs_base/DebugServer/bin/DSLite in your CCStudio folder)}"
for try in 1 2 3 4; do sleep 2
  "$DS" flash -c "$REPO/mspm33c321a/MSPM33C321A_$SER.ccxml" -e -f -v "$IMG" > "${FLASH_LOG:-/dev/null}" 2>&1
  if grep -q "verification successful" "${FLASH_LOG:-/dev/null}" 2>/dev/null; then echo "flashed (try $try)"; exit 0; fi
  [ -z "${FLASH_LOG:-}" ] && { echo "set FLASH_LOG"; exit 2; }
done
echo "FLASH FAILED"; tail -5 "$FLASH_LOG"; exit 1
