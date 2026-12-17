#!/bin/bash
# Needs the board on its probe. Back up first, then flash and read the result block 3 times plus the flipped-bit image, then restore.
# Usage: PROBE=<probe serial> OCD=<xPack OpenOCD folder> ports/classb-c1104/run.sh
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; cd "$HERE"
python3 "$REPO/tools/frl/frl.py" backup --board mspm0c1104 --probe "$PROBE"
python3 host/run_tests.py out/classb_c1104.bin out/classb/classb_c1104.map
echo "Restore with: python3 tools/frl/frl.py restore --probe <probe serial> <the backup folder printed above>"
