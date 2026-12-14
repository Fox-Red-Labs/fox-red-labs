#!/bin/bash
# Three runs of the self-test on the LP-EM-CC2755P10: build once, then flash and capture 45 s each. Needs PROBE and CONSOLE in the environment. Logs: logs/cc2755p10/selftest${TAG}-run<N>.log (TAG, for example -postfix, is in the name when set)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; L="$HERE/logs/cc2755p10"; mkdir -p "$L"; export OUT="${OUT:-$HERE/out}"
"$HERE/build.sh" selftest "$HERE/boards/cc2755p10/st.syscfg" "$HERE/test/selftest.c" -DFR_SPI_INTERNAL_LOOPBACK 2>&1 | tail -1
for n in 1 2 3; do "$HERE/run_retry.sh" "$OUT/selftest/selftest.out" "$L/selftest${TAG:-}-run$n.log" 45 > /dev/null 2>&1 || echo "run $n: flash exit nonzero"; echo "run $n: $(tail -1 "$L/selftest${TAG:-}-run$n.log.flash")"; done
python3 "$HERE/check_selftest.py" "$L"/selftest${TAG:-}-run[123].log
