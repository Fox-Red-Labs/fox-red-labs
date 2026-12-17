#!/bin/bash
# Re-run the OpenOCD cc27xx test on an LP-EM-CC2755P10. No board image is built; the driver is built once from ports/openocd-cc23xx.
#   SERIAL=<XDS110 serial> OPENOCD=<built openocd tree> R=<scratch folder> ports/openocd-cc27xx-cc2755p10/build.sh <backup folder>
# Needs the board backed up first (the lab's backup tool); the last step writes that backup's main flash back.
set -eu
H=$(cd "$(dirname "$0")" && pwd); REPO=$(cd "$H/../.." && pwd)
B="${1:?usage: build.sh <backup folder>}"; : "${SERIAL:?}" "${OPENOCD:?}" "${R:?}"; mkdir -p "$R"; cp "$B/main-flash.bin" "$R/orig.bin"
bash "$REPO/ports/openocd-cc23xx/gate/backup.sh" "$R"            # DSLite reads, twice
bash "$REPO/ports/openocd-cc23xx/gate/ocd-readonly.sh" "$R"      # identity and dump, no write
export R
for n in 1 2 3; do rm -f "$R/readback.bin"
  python3 "$REPO/tools/frl/lock.py" exec --serial "$SERIAL" -- "$OPENOCD/src/openocd" -s "$OPENOCD/tcl" -c "adapter serial $SERIAL" -f board/ti_lp_em_cc2755p10.cfg -f "$H/host/ocd-write-back.tcl" > "$H/logs/ocd-write-back-run$n.txt" 2>&1
  if cmp "$R/orig.bin" "$R/readback.bin"; then echo "run $n: read-back equal"; else echo "run $n: read-back DIFFERS"; fi | tee -a "$H/logs/ocd-write-back-cmp.txt"
done
