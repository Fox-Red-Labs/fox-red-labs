#!/bin/bash
# Three runs of the OPA study: full sweep (opa_sweep.py) and the clip study (opa_static.py), a chip reset before each.
# usage: run_all.sh <probe serial>   (needs /usr/bin/python3 with pyserial); logs go to ../logs
cd "$(dirname "$0")"
for r in 1 2 3; do
  /usr/bin/python3 opa_sweep.py "$1" ../logs/opa-sweep-raw-run$r.txt > ../logs/opa-sweep-run$r.txt 2>&1
  /usr/bin/python3 opa_static.py "$1" ../logs/opa-static-raw-run$r.txt > ../logs/opa-static-run$r.txt 2>&1
done
echo finished
