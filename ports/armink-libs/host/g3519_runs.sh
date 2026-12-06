#!/bin/bash
# Three functional FlashDB runs on the LP-MSPM0G3519, one after the other. FRL_PROBE is the board's probe serial.
cd "$(dirname "$0")/.."
export ARMINK_BOARD=g3519
for r in 1 2 3; do
  python3 -I host/flashdb_test.py --run $r --rounds 4 --log logs/g3519-flashdb-run$r.log > /dev/null 2>&1
  tail -1 logs/g3519-flashdb-run$r.log
done
