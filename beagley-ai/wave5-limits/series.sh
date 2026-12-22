#!/bin/bash
# Run on the BeagleY-AI as root. Usage: series.sh N RUNS  -> RUNS runs of conc.sh N; stops at the first wedge (a stream left running) and says so.
for r in $(seq 1 $2); do ./conc.sh $1 | sed "s/^/run$r /"; pgrep -f "gst-launch-1.0 -e -q filesrc" >/dev/null && { echo "run$r WEDGE: reboot needed"; exit 2; }; done
