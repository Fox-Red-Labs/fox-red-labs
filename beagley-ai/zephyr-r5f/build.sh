#!/bin/bash
# Build the R5F images on the Mac mini (Zephyr workspace on the case-safe sparse image at /Volumes/zephyr, real path has no space).
#   ./build.sh        builds hello (samples/hello_world, RAM console) and the RPMsg echo app
# Needs: Zephyr workspace at $ZP with modules open-amp and libmetal (west update open-amp libmetal), ARM EABI toolchain at $TC.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
V=${V:-/Volumes/zephyr}; ZP=${ZP:-$V/zephyr-am62l}; TC=${TC:-$V/zephyr-toolchain}
. "$ZP/.venv/bin/activate"
export ZEPHYR_BASE="$ZP/zephyr" ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE="$TC/arm-zephyr-eabi/bin/arm-zephyr-eabi-"
B=beagley_ai/j722s/mcu_r5f0_0
cd "$ZEPHYR_BASE"
# 1. stock hello_world, console moved to the RAM console (no UART), no OpenAMP
west build -p always -b $B samples/hello_world -d "$HERE/build-hello" -- \
  -DEXTRA_DTC_OVERLAY_FILE="$HERE/app/boards/beagley_ai_j722s_mcu_r5f0_0.overlay" \
  -DCONFIG_RAM_CONSOLE=y -DCONFIG_UART_CONSOLE=n -DCONFIG_SERIAL=n > "$HERE/build-hello.log" 2>&1; echo "hello rc=$?"
# 2. RPMsg echo app
west build -p always -b $B "$HERE/app" -d "$HERE/build-echo" > "$HERE/build-echo.log" 2>&1; echo "echo rc=$?"
for d in hello echo; do
  echo "== $d"; "$TC/arm-zephyr-eabi/bin/arm-zephyr-eabi-size" "$HERE/build-$d/zephyr/zephyr.elf"
  ls -l "$HERE/build-$d/zephyr/zephyr.elf" "$HERE/build-$d/zephyr/zephyr.bin" 2>/dev/null
  shasum -a 256 "$HERE/build-$d/zephyr/zephyr.elf"
done
