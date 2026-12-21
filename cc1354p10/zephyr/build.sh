#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026, rupolom
# Build a Zephyr app for the CC1354P10 out of tree: Zephyr v4.5.0 as it is in ~/zephyr-ti,
# TI's SoC/board files (zephyrproject-rtos/zephyr PR #116784 at 846c959, kept unchanged in
# third-party/zephyr-pr-116784/files, in this folder or, if not there, two levels up, where a
# repository that holds this folder may keep upstream code; SOURCE.md there says what they are)
# and this folder as a Zephyr module (SoC wrapper, HAL build, DTS, board extension).
# Nothing in the Zephyr tree or in TI's files is edited: the build uses a copy of
# those files with patches/*ti-pr-116784*.patch applied. Runs on Linux (written under WSL);
# needs no root and no west.
#
#   build.sh hello                       app/hello for lp_em_cc1354p10_1
#   build.sh hello --pristine            same, from an empty build folder
#   build.sh hello --board cc1352p7_lp   in-tree board (toolchain check; uses the pinned hal_ti)
#   build.sh <app dir> ...               any app folder (name under app/, or a path)
#   build.sh hello --ccfg                also puts the customer configuration (CCFG) into the
#                                        image; flashing that image replaces the chip's CCFG
# Options: --board <board> (default lp_em_cc1354p10_1), --out <name> (build folder name),
#          --pristine, and anything after "--" goes to cmake (for example -- -DCONFIG_PM=y).
#          --ccfg (lp_em_cc1354p10_1 only): merges the board's _ccfg.conf and _ccfg.overlay.
#          Without it the image holds main flash only and the chip keeps its CCFG.
#          --conf <file> and --overlay <file> (each may be repeated): a Kconfig or
#          devicetree fragment merged after the board's bench files (lp_em_cc1354p10_1
#          only) and the app's final.conf / final.overlay. Path as given, or relative to this folder
#          (for example --conf subsys/subg_join/join.conf).
# Output: ~/zephyr-build/<name>/zephyr/zephyr.hex (and .elf, .map, zephyr.dts, .config).
# Deletes: with --pristine the build folder ~/zephyr-build/<name>; and the patched copy
# ~/zephyr-build/ti-pr-116784-patched whenever it is remade. Nothing else is removed.
#
# One-time inputs (see README.md; tools/fetch-inputs.sh fetches them all into a new folder):
# the Zephyr tree, SDK, Python environment and modules under ~/zephyr-ti, and the HAL
# overlay ~/zephyr-ti/hal-cc13x4 made by tools/make-hal-overlay.sh. TI_PR_116784_SRC names
# another copy of the pull request's files than the kept one. Also used: $HAL_TI_LPF2, default ~/hal_ti/simplelink_lpf2
# (drivers and Zephyr DPL); fetch-inputs.sh puts it at <folder>/hal_ti/simplelink_lpf2.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ZT=${SUBG_ZEPHYR_TI:-$HOME/zephyr-ti}
T=${SUBG_ZEPHYR_BUILD:-$HOME/zephyr-build}

USAGE="usage: build.sh <app> [--board <board>] [--out <name>] [--pristine] [--ccfg] [--conf <file>] [--overlay <file>] [-- cmake args]"
[ $# -ge 1 ] || { echo "$USAGE" >&2; exit 2; }
APP=$1; shift
case $APP in -*) echo "the app comes first, before any option" >&2; echo "$USAGE" >&2; exit 2 ;; esac
BOARD=lp_em_cc1354p10_1 OUTNAME="" PRISTINE="" CCFG="" EXTRA=() XCONF="" XOVL=""
while [ $# -gt 0 ]; do
  case $1 in
    --board|--out|--conf|--overlay) case ${2-} in ""|--*) echo "$1 needs a value" >&2; echo "$USAGE" >&2; exit 2 ;; esac ;;
  esac
  case $1 in
    --board) BOARD=$2; shift 2 ;;
    --out) OUTNAME=$2; shift 2 ;;
    --pristine) PRISTINE=1; shift ;;
    --ccfg) CCFG=1; shift ;;
    --conf|--overlay)
      f=$2; [ -f "$f" ] || f=$HERE/$2
      [ -f "$f" ] || { echo "no such file: $2" >&2; exit 2; }
      f=$(cd "$(dirname "$f")" && pwd)/$(basename "$f")
      if [ "$1" = --conf ]; then XCONF="$XCONF;$f"; else XOVL="$XOVL;$f"; fi
      shift 2 ;;
    --) shift; EXTRA=("$@"); break ;;
    *) echo "unknown option $1" >&2; echo "$USAGE" >&2; exit 2 ;;
  esac
done
if [ -d "$HERE/app/$APP" ]; then APPDIR=$HERE/app/$APP
elif [ -d "$APP" ]; then APPDIR=$(cd "$APP" && pwd)
else echo "no such app: $APP (a name under app/, or a path)" >&2; echo "$USAGE" >&2; exit 2; fi
NAME=${OUTNAME:-zephyr-$(basename "$APPDIR")-$BOARD}
# The build folder is removed with --pristine, so its name must be one plain folder name.
case $NAME in ""|.|..|*/*|-*) echo "--out takes a plain folder name, not a path: $NAME" >&2; exit 2 ;; esac
OUT=$T/$NAME

export ZEPHYR_BASE=$ZT/zephyr
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export ZEPHYR_SDK_INSTALL_DIR=$ZT/zephyr-sdk-1.0.1
# SUBG_EXTRA_PATH and SUBG_PYTHON let a wrapper script put another tool
# environment in front: CHIP's build needs gn, zap-cli and Python modules of its own.
export PATH=${SUBG_EXTRA_PATH:+$SUBG_EXTRA_PATH:}$ZT/py/bin:$HOME/opt/bin:/usr/local/bin:/usr/bin:/bin
# Read by the Kconfig and CMake files (soc/ti/cc13x4_cc26x4, hal/).
PR_SRC=$HERE/third-party/zephyr-pr-116784/files
[ -d "$PR_SRC" ] || PR_SRC=$HERE/../../third-party/zephyr-pr-116784/files
PR_SRC=${TI_PR_116784_SRC:-$PR_SRC}
export TI_PR_116784=$T/ti-pr-116784-patched
export CC13X4_HAL=${CC13X4_HAL:-$ZT/hal-cc13x4}
export HAL_TI_LPF2=${HAL_TI_LPF2:-$HOME/hal_ti/simplelink_lpf2}

M=$ZT/modules
MODULES="$M/hal/cmsis_6;$M/hal/cmsis;$M/lib/picolibc"
ARGS=()
case $BOARD in
  lp_em_cc1354p10_1)
    for d in "$PR_SRC/soc/ti/simplelink/cc13x4_cc26x4" "$CC13X4_HAL/source" "$HAL_TI_LPF2/source"; do
      [ -d "$d" ] || { echo "missing $d (see README.md)" >&2; exit 1; }
    done
    # Patched copy of the PR's files, remade when a patch is added, removed or changed, or
    # when one of the files is. The stamp holds each patch's name and SHA-256 and one
    # SHA-256 over the files.
    STAMP=$TI_PR_116784/.subg-patched REDO=""
    PATCHES=$(cd "$HERE/patches" && sha256sum ./*ti-pr-116784*.patch 2>/dev/null || true)
    PATCHES="$PATCHES"$'\n'"files $(cd "$PR_SRC" && find . -type f | LC_ALL=C sort | xargs sha256sum | sha256sum)"
    [ -f "$STAMP" ] && [ "$(cat "$STAMP")" = "$PATCHES" ] || REDO=1
    if [ -n "$REDO" ]; then
      rm -rf "$TI_PR_116784"; mkdir -p "$T"; cp -a "$PR_SRC" "$TI_PR_116784"
      for f in "$HERE"/patches/*ti-pr-116784*.patch; do
        [ -e "$f" ] || continue
        # A patch that does not apply stops the build; no stamp is written, so the next run starts over.
        patch -s -N -p1 -d "$TI_PR_116784" < "$f" || { echo "patch failed: $(basename "$f")" >&2; exit 1; }
        echo "applied $(basename "$f")"
      done
      echo "$PATCHES" > "$STAMP"
    fi
    # TI's board and DTS files from the patched copy of the PR tree; this folder's come in as a module.
    ARGS+=("-DBOARD_ROOT=$TI_PR_116784" "-DDTS_ROOT=$TI_PR_116784" "-DZEPHYR_EXTRA_MODULES=$HERE")
    ;;
  *) [ -z "$CCFG" ] || { echo "--ccfg is for lp_em_cc1354p10_1 only" >&2; exit 2; }
     MODULES="$M/hal/ti;$MODULES" ;;   # in-tree TI boards use the hal_ti pinned by v4.5.0
esac

# An app that needs more Zephyr modules (OpenThread, mbedTLS) names them in modules.list,
# one path per line under the Zephyr tree's modules folder (~/zephyr-ti/modules by default).
if [ -f "$APPDIR/modules.list" ]; then
  # A last line without a line ending, Windows line endings and trailing blanks are accepted.
  while read -r m || [ -n "$m" ]; do
    m=${m%$'\r'}; m=${m%"${m##*[![:space:]]}"}   # line ending and trailing blanks off
    [ -n "$m" ] || continue
    [ -d "$M/$m" ] || { echo "missing module $M/$m" >&2; exit 1; }
    MODULES="$MODULES;$M/$m"
  done < "$APPDIR/modules.list"
fi

# Kconfig and devicetree fragments, in this order: the board's bench files (lp_em_cc1354p10_1
# only: _bench.conf / _bench.overlay, then every _bench_*.conf / _bench_*.overlay beside them),
# with --ccfg the board's _ccfg files, the app's final.conf / final.overlay (for example an
# application that must keep the console off the UART), then --conf / --overlay.
CONF="" OVL=""
if [ "$BOARD" = lp_em_cc1354p10_1 ]; then
  B=$HERE/boards/ti/$BOARD/$BOARD
  CONF=${B}_bench.conf OVL=${B}_bench.overlay
  for f in "${B}"_bench_*.conf; do [ -e "$f" ] && CONF="$CONF;$f"; done
  for f in "${B}"_bench_*.overlay; do [ -e "$f" ] && OVL="$OVL;$f"; done
  [ -n "$CCFG" ] && CONF="$CONF;${B}_ccfg.conf" OVL="$OVL;${B}_ccfg.overlay"
fi
[ -f "$APPDIR/final.conf" ] && CONF="$CONF;$APPDIR/final.conf"
[ -f "$APPDIR/final.overlay" ] && OVL="$OVL;$APPDIR/final.overlay"
CONF="$CONF$XCONF" OVL="$OVL$XOVL"
[ -n "$CONF" ] && ARGS+=("-DEXTRA_CONF_FILE=${CONF#;}")
[ -n "$OVL" ] && ARGS+=("-DEXTRA_DTC_OVERLAY_FILE=${OVL#;}")

[ -n "$PRISTINE" ] && rm -rf "$OUT"
mkdir -p "$T"
cmake -GNinja -S "$APPDIR" -B "$OUT" -DBOARD="$BOARD" \
  -DZEPHYR_MODULES="$MODULES" \
  -DPython3_EXECUTABLE="${SUBG_PYTHON:-$ZT/py/bin/python3}" \
  -DDTC="$ZEPHYR_SDK_INSTALL_DIR/hosttools/sysroots/x86_64-pokysdk-linux/usr/bin/dtc" \
  "${ARGS[@]}" "${EXTRA[@]}"
time ninja -C "$OUT"
echo "built $NAME: $OUT/zephyr/zephyr.hex"
