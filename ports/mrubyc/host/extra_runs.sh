#!/bin/bash
# Two extra board runs on variant images: allocator profile (exact pool peak) and the 64-bit Integer image. Run from the repository root.
#   ports/mrubyc/host/extra_runs.sh <scratch dir>
set -u
PROBE_SERIAL="${PROBE_SERIAL:?set PROBE_SERIAL to the XDS110 serial of your LaunchPad}"
S="$1"; R="$(pwd)"
NOBENCH=1 python3 tools/frl/lock.py exec --serial "$PROBE_SERIAL" -- python3 ports/mrubyc/host/mrubyc_host.py run "$S/ladder-prof/mrubyc.out" "$S/out/mrubyc-ref" "$S/out/mrb" ports/mrubyc/logs/prof > ports/mrubyc/logs/prof-stdout.txt 2>&1
tail -1 ports/mrubyc/logs/prof-stdout.txt
python3 tools/frl/lock.py exec --serial "$PROBE_SERIAL" -- python3 ports/mrubyc/host/mrubyc_host.py run "$S/ladder-int64/mrubyc.out" "$S/out-int64/mrubyc-ref" "$S/out/mrb" ports/mrubyc/logs/int64 > ports/mrubyc/logs/int64-stdout.txt 2>&1
tail -1 ports/mrubyc/logs/int64-stdout.txt
