#!/bin/bash
# Runs host/ccs.js through CCStudio's scripting launcher; retries when the scripting server answers "Module Closed" (it does that now and then).
HERE="$(cd "$(dirname "$0")" && pwd)"; SER="$1"; shift
RUN="${CCS_RUN:-$(ls /Applications/ti/ccs*/ccs/scripting/run.sh | tail -1)}"
CCX="$HERE/MSPM33C321A_$SER.ccxml"; sed -e "s/@SERIAL@/$SER/g" "$HERE/target.ccxml.template" > "$CCX"
for try in $(seq 1 15); do
  out=$("$RUN" "$HERE/ccs.js" "$CCX" "$@" 2>&1); rc=$?
  if echo "$out" | grep -q "Module Closed"; then sleep 8; continue; fi
  echo "$out" | grep -v "^GEL:" | grep -v '^$'; exit $rc
done
echo "scripting server kept answering Module Closed"; exit 1
