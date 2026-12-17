#!/bin/bash
# run3.sh <image> : three fresh RAM loads of one built image, console captured to logs/<image>-r1..r3.log.
# Needs build/<image>/<image>.out (build.sh), CCStudio's scripting shell (FRL_CCS_RUN = path of its ccs/scripting/run.sh), FRL_CCXML (see tools/conn.js)
# and the probe's console port in FRL_PORT. Only one program may use the probe at a time.
# Under a heavy Mac load the debugger's 120 s scripting timeout can expire: set FRL_RAM_RUN to a copy of tools/ram_run.js with a larger setScriptingTimeout.
cd "$(dirname "$0")"
for r in 1 2 3; do
  python3 host/run_image.py build/$1/$1.out logs/$1-r$r.log --timeout 300 || echo "RUN $r FAILED"
done
