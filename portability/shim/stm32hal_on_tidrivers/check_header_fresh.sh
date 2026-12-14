#!/bin/bash
# Fails when stm32_hal_tidrivers.h is not what gen_header.py makes from the MSPM0 layer's current header (the MSPM0 env var picks the folder).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; MSPM0="${MSPM0:-$HERE/../stm32hal_on_mspm0}"; T="$(mktemp)"; trap 'rm -f "$T"' EXIT
python3 "$HERE/gen_header.py" "$MSPM0/stm32_hal_mspm0.h" > "$T"
if ! diff -q "$T" "$HERE/stm32_hal_tidrivers.h" > /dev/null; then echo "STALE: stm32_hal_tidrivers.h differs from gen_header.py output; run: python3 gen_header.py $MSPM0/stm32_hal_mspm0.h > stm32_hal_tidrivers.h"; diff "$T" "$HERE/stm32_hal_tidrivers.h" | head -20; exit 1; fi
echo "header fresh"
