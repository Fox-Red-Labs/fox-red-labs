#!/bin/bash
# build.sh <tree> <sample path in tree> <out name> [extra west args after --]
# Builds one Zephyr sample for lp_mspm33c321a and prints its flash and RAM use.
#   TREE_450 and TREE_MAIN are git worktrees of Zephyr v4.5.0 and of main (2026-12-07, commit 2187a85b3e7).
#   Needs a Zephyr Python venv (west), the Zephyr SDK 0.17.4 GCC 12.2 (cross-compile variant), and hal_ti,
#   cmsis_6 and picolibc checked out as module folders (west update hal_ti cmsis_6 picolibc --narrow).
# Set these three folders for your Mac (examples below); there are no defaults.
#   WORK=$HOME/zephyr-work    holds the two Zephyr checkouts (z450, zmain) and out/
#   ZW=$HOME/zephyr-modules   holds .venv and modules/ (lib/picolibc, hal/cmsis_6, hal/ti)
#   TC=$HOME/zephyr-sdk-0.17.4/arm-zephyr-eabi   the SDK's GCC 12.2 folder
set -u
WORK="${WORK:?set WORK}"
ZW="${ZW:?set ZW}"
TC="${TC:?set TC}"
TREE="$1"; SAMPLE="$2"; OUT="$3"; shift 3
[ "${1:-}" = "--" ] && shift
source "$ZW/.venv/bin/activate"
export ZEPHYR_BASE="$WORK/$TREE" ZEPHYR_TOOLCHAIN_VARIANT=cross-compile CROSS_COMPILE="$TC/bin/arm-zephyr-eabi-"
export ZEPHYR_EXTRA_MODULES="$ZW/modules/lib/picolibc;$ZW/modules/hal/cmsis_6;$ZW/modules/hal/ti"
[ -d /opt/ST/STM32CubeCLT_1.22.0/Ninja/bin ] && export PATH=/opt/ST/STM32CubeCLT_1.22.0/Ninja/bin:$PATH
mkdir -p "$WORK/out" logs
cd "$WORK" || exit 1   # a west workspace root (WORK/.west, manifest path = any tree); ZEPHYR_BASE picks the tree
SECONDS=0
if [ "${PROBE:-0}" = 1 ]; then
  # Probe mode: configure, then compile only the app's own sources. Answers "does this sample build for the board's devicetree?"
  # without compiling the C library again.
  if west build -p always -b lp_mspm33c321a "$ZEPHYR_BASE/$SAMPLE" -d "$WORK/out/$OUT" --cmake-only -- "$@" > "$WORK/out/$OUT.log" 2>&1 \
     && ninja -C "$WORK/out/$OUT" app >> "$WORK/out/$OUT.log" 2>&1; then
    echo "APP COMPILES $OUT in ${SECONDS}s"
  else
    echo "APP FAIL $OUT in ${SECONDS}s"; grep -E "error:|CMake Error|#error|undeclared|fatal error" "$WORK/out/$OUT.log" | head -6
  fi
  exit 0
fi
if west build -p always -b lp_mspm33c321a "$ZEPHYR_BASE/$SAMPLE" -d "$WORK/out/$OUT" -- "$@" > "$WORK/out/$OUT.log" 2>&1; then
  echo "BUILD OK $OUT in ${SECONDS}s"; grep -E "^\s*(FLASH|RAM|Flash|SRAM)" "$WORK/out/$OUT.log" | tail -3
else
  echo "BUILD FAIL $OUT in ${SECONDS}s"; grep -E "error:|CMake Error|#error|undeclared|fatal error" "$WORK/out/$OUT.log" | head -6
fi
