#!/bin/bash
# The whole logged sequence, in the order it ran: Mac builds, the stock-Unity run, 3 runs of each suite with the patched Unity, the width rungs.
#   PROBE=<probe serial> bash host/run_all.sh
# Each board step builds, runs tools/preflight_image.py (a REFUSE stops it), writes the main flash and reads it back (flash_run.sh).
HERE="$(cd "$(dirname "$0")/.." && pwd)"; cd "$HERE" || exit 2; : "${PROBE:?set PROBE to your XDS110 probe serial}"
KNOWN=test_PASS_int_equal_across_widths_truncates,test_PASS_uint8_value_above_255_is_cut,test_PASS_hex8_value_above_255_is_cut,test_PASS_char_value_above_255_is_cut,test_PASS_int8_negative_from_wide_value
for s in suite_check suite_traps; do SUITE=$s bash build_mac.sh && cp out/$s-mac/output.txt logs/mac-$s.txt; done
# stock Unity (no patch), one run
SUITE=suite_check RUNS=1 bash flash_run.sh logs/stock-run && cp out/suite_check-default/preflight.txt logs/preflight-stock.txt
python3 host/check_run.py --suite suite_check --variant stock --mac logs/mac-suite_check.txt --known $KNOWN --log logs/grade-stock-suite_check.txt logs/stock-run1-suite_check.txt
# patched Unity, three runs each
for s in suite_check suite_traps; do
  SUITE=$s PATCH=1 RUNS=3 bash flash_run.sh logs/run && cp out/$s-default-patched/preflight.txt logs/preflight-$s.txt && cp out/$s-default-patched/size.txt logs/size-$s.txt
  python3 host/check_run.py --suite $s --variant patched --mac logs/mac-$s.txt --log logs/grade-$s.txt logs/run1-$s.txt logs/run2-$s.txt logs/run3-$s.txt
done
bash host/run_rungs.sh
