#!/bin/bash
# BUILD ONLY: builds TI's gpio_toggle_output for the LP-MSPM0C1104 into out/ and writes out/blink.bin. Touches no probe.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
SDK="$(python3 "$REPO/tools/frl/toolpath.py" mspm0_sdk --path)"
rm -rf "$HERE/out/blink"; mkdir -p "$HERE/out/blink"
cp -R "$SDK/examples/nortos/LP_MSPM0C1104/driverlib/gpio_toggle_output" "$HERE/out/blink/"
bash "$REPO/mspm0g3507/mcu-bench/sdk-common/sdkmake.sh" "$HERE/out/blink/gpio_toggle_output/ticlang" > "$HERE/logs/build-raw.txt" 2>&1
OBJCOPY="$(dirname "$(python3 "$REPO/tools/frl/toolpath.py" ticlang)")/tiarmobjcopy"
"$OBJCOPY" -O binary "$HERE/out/blink/gpio_toggle_output/ticlang/gpio_toggle_output.out" "$HERE/out/blink.bin"
ls -l "$HERE/out/blink.bin"
