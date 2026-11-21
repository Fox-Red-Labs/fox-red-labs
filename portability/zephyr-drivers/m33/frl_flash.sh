#!/bin/bash
# Twister --flash-command for the LP-MSPM33C321A: frl flash (DSLite write plus read-back) of the build's zephyr.elf, then a reset.
# Twister passes: --build-dir <dir> --board-id <probe serial>. Back the board up first (tools/benchmark/backup.py save).
set -eu
while [ $# -gt 0 ]; do case "$1" in --build-dir) B="$2"; shift 2;; --board-id) S="$2"; shift 2;; *) shift;; esac; done
REPO="${FRL_REPO:-$(cd "$(dirname "$0")/../../.." && pwd)}"
python3 "$REPO/tools/frl/frl.py" flash --board "${FRL_BOARD:-mspm33c321a}" --image "$B/zephyr/zephyr.elf" --probe "$S"
/Applications/ti/ccs2101/ccs/ccs_base/common/uscif/xds110/xds110reset -s "$S" -a toggle -d 200 >/dev/null 2>&1 || true
