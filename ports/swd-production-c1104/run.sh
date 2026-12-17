#!/bin/bash
# Needs the board on its probe. Backs up first, runs 3 programming cycles and 3 halt-and-program runs, then prints the restore command.
# Usage: PROBE=<probe serial> OCD=<xPack OpenOCD folder> ports/swd-production-c1104/run.sh
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"; cd "$HERE"
python3 "$REPO/tools/frl/frl.py" backup --board mspm0c1104 --probe "$PROBE"
python3 host/cycle.py out/blink.bin --cycles 3
for n in 1 2 3; do host/recover_program.sh "$HERE/out/blink.bin" "logs/recover$n"; done
echo "Restore with: python3 tools/frl/frl.py restore --probe <probe serial> <the backup folder printed above>"
