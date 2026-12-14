#!/bin/bash
# Flash each console image (frl flash), then run the loss test. FRL_PROBE = the probe serial. Run from the repository root.
set -u; D="ports/armink-libs/consoletest"; : "${FRL_PROBE:?set FRL_PROBE}"
for d in 0 50 500; do
  python3 tools/frl/frl.py flash --board mspm0g3519 --image $D/out/d$d/console.out --probe $FRL_PROBE | tail -1
  python3 -I $D/host/console_loss.py --runs 20 --mode hold --delay $d --log $D/logs/hold-d$d.txt | tail -1
done
python3 tools/frl/frl.py flash --board mspm0g3519 --image $D/out/d0/console.out --probe $FRL_PROBE | tail -1
python3 -I $D/host/console_loss.py --runs 20 --mode reopen --delay 0 --log $D/logs/reopen-d0.txt | tail -1
