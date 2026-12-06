#!/bin/bash
# Flash the built image to one LP-MSPM33C321A with TI's DSLite (never OpenOCD), under the probe lock, after the image preflight.
#   ports/jerryscript/board/flash.sh <XDS110 serial> [image.out]
# Save the board's flash first (mspm33c321a/AGENTS.md, "Start here"): read main flash twice and compare.
set -eu
S="${1:?probe serial}"; REPO="$(cd "$(dirname "$0")/../../.." && pwd)"
IMG="${2:-$REPO/out/jerryscript/board-${PROFILE:-es.next}/jerryscript.out}"
DSL="$(python3 "$REPO/tools/frl/toolpath.py" dslite)" || exit 2   # FRL_DSLITE overrides
python3 "$REPO/tools/preflight_image.py" mspm33c321a "$IMG" | tail -1
python3 "$REPO/tools/frl/lock.py" exec --serial "$S" --op "jerryscript flash" -- "$DSL" flash -c "$REPO/mspm33c321a/MSPM33C321A_$S.ccxml" -e -f -v "$IMG"
