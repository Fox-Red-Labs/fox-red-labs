#!/bin/bash
# Build the native meter and prove it three times with Gurux's Python client. Logs: logs/host-run{1,2,3}.log, logs/store.log.
# The client is the GPL-2.0 gurux-dlms package, installed into a throwaway venv in the scratch folder; nothing of it enters this repo.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"
./build_host.sh
VENV="${FRL_SCRATCH:-/Volumes/Seagate/frl-scratch}/st-metering/venv"
[ -x "$VENV/bin/python" ] || { python3 -m venv "$VENV"; "$VENV/bin/pip" install -q gurux-dlms==1.0.204 gurux-common==1.0.13; }
mkdir -p logs
( cd out/host && ./test_store ) | tee logs/store.log | tail -1
for i in 1 2 3; do
  "$VENV/bin/python" -I -u host/test_dlms.py 2>&1 | grep -v "is applied" > logs/host-run$i.log || true
  tail -1 logs/host-run$i.log
done
