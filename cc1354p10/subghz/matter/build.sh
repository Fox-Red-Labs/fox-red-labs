#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
#
# Builds TI's Matter lighting app for the CC1354P10 on the S1G Thread radio, and the
# chip-tool controller that pairs it. For Linux or WSL (GNU tools, no root).
#
#   build.sh light --joiner <code> [--board 1|6]   the light (default board 1: LP-EM-CC1354P10-1)
#   build.sh chip-tool                             the controller, for this computer
#
# <code> is the Thread joiner code (PSKd), 6 to 32 characters: digits and capital letters
# without I, O, Q and Z. Give pair-light.sh the same one.
#
# Your Matter checkout is not changed. The script opens a private mount namespace and puts a
# copy-on-write overlay over the checkout at the same path (Pigweed records absolute paths);
# every write lands in $SUBG_MATTER_WORK. Needs Linux 5.11 or later with user namespaces,
# and CMake on the path.
#
# Variables: MATTER_TI          TI's Matter checkout, bootstrapped   (~/matter-ti)
#            SUBG_DRIVER_DIR    cc1354p10/subghz of this repository  (the folder above this one)
#            SYSCONFIG_ROOT     SysConfig 1.27.0                     (~/ti/sysconfig_1.27.0)
#            SUBG_MATTER_WORK   overlay and build output, about 1.5 GB (~/matter-subg-work)
#            SUBG_MATTER_OUT    finished files                       (out/ beside this script)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
M=$(realpath "${MATTER_TI:-$HOME/matter-ti}")
DRIVER=$(realpath "${SUBG_DRIVER_DIR:-$HERE/..}")
SYSCFG=${SYSCONFIG_ROOT:-$HOME/ti/sysconfig_1.27.0}
WORK=${SUBG_MATTER_WORK:-$HOME/matter-subg-work}
OUT=${SUBG_MATTER_OUT:-$HERE/out}
WANT=5cff9d3ab45c   # matter-v1.5-ti-1.1

die() { echo "build.sh: $*" >&2; exit 2; }
usage() { sed -n '8,9p' "$0" | cut -c3- >&2; exit 2; }

INNER=""
[ "${1:-}" = "--inner" ] && { INNER=1; shift; }
APP=${1:-}; [ -n "$APP" ] || usage; shift
BOARD=1 PSKD=""
while [ $# -gt 0 ]; do
  case $1 in
    --board) BOARD=${2:-}; shift 2 || usage ;;
    --joiner) PSKD=${2:-}; shift 2 || usage ;;
    *) echo "unknown option $1" >&2; usage ;;
  esac
done
case $APP in light|chip-tool) ;; *) echo "unknown target $APP" >&2; usage ;; esac
case $BOARD in 1|6) ;; *) die "--board takes 1 or 6" ;; esac
[ "$APP" = chip-tool ] || [[ $PSKD =~ ^[0-9A-HJ-NPR-Y]{6,32}$ ]] || die "--joiner needs 6 to 32 digits or capital letters, without I, O, Q and Z"

[ -f "$M/scripts/activate.sh" ] || die "no Matter checkout at $M (set MATTER_TI)"
[ -f "$DRIVER/ot-ti-subg/radio_subg.c" ] || die "no S1G driver at $DRIVER (set SUBG_DRIVER_DIR)"
command -v cmake > /dev/null || die "cmake is not on the path; TI's SDK libraries are built with it"
[ "$APP" = chip-tool ] || [ -d "$SYSCFG" ] || die "no SysConfig at $SYSCFG (set SYSCONFIG_ROOT)"
case $(git -C "$M" rev-parse HEAD) in $WANT*) ;; *) die "$M is not at $WANT (tag matter-v1.5-ti-1.1)" ;; esac

if [ -z "$INNER" ]; then
  mkdir -p "$WORK/upper" "$WORK/work" "$OUT"
  ARGS=("$APP" --board "$BOARD"); [ -z "$PSKD" ] || ARGS+=(--joiner "$PSKD")
  exec unshare -r -m bash "$0" --inner "${ARGS[@]}"
fi

mount -t overlay overlay -o "lowerdir=$M,upperdir=$WORK/upper,workdir=$WORK/work,userxattr" "$M"
[ "$(stat -f -c %T "$M")" = overlayfs ] || die "the overlay is not in place; stopping before any file is changed"
cd "$M"
if [ ! -f "$WORK/upper/.subg-clean" ]; then
  # Inside the overlay only: drop local edits of the checkout, so the build starts from TI's release.
  git diff --name-only --ignore-submodules HEAD | xargs -r git checkout -q HEAD --
  git ls-files --others --exclude-standard -- examples third_party/openthread/platforms/ti | xargs -r rm -f
  touch "$WORK/upper/.subg-clean"
fi
set +u; source scripts/activate.sh > /dev/null; set -u

if [ "$APP" = chip-tool ]; then
  # On-network pairing only: no Bluetooth, no Wi-Fi, BoringSSL built from source.
  gn gen --root=examples/chip-tool out/chip-tool --args='chip_crypto="boringssl" chip_config_network_layer_ble=false chip_enable_wifi=false chip_mdns="minimal" chip_build_tests=false is_debug=false matter_commandline_enable_perfetto_tracing=false matter_enable_tracing_support=false config_use_interactive_mode=false chip_enable_openthread=false' > /dev/null
  ninja -C out/chip-tool chip-tool
  cp out/chip-tool/chip-tool "$OUT/chip-tool"
  echo "wrote $OUT/chip-tool"
  exit 0
fi

ROOTDIR=examples/lighting-app/ti/cc13x4_26x4
TIB=LP_EM_CC1354P10_$BOARD
python3 -I "$HERE/platform/apply.py" "$M" "$DRIVER" "$ROOTDIR"
# OpenThread is built from source: the band and the radio are build-time settings.
gn gen --root="$ROOTDIR" "out/light-$BOARD" --args="ti_simplelink_board=\"$TIB\" ti_sysconfig_root=\"$SYSCFG\" chip_openthread_target=\"\" subg_radio=true openthread_project_core_config_file=\"openthread-core-subg-matter-wrapper.h\" subg_thread_joiner_pskd=\"$PSKD\"" | { grep -v '^Done\. Made' || true; }
# Matter's build prints EXEC FAILED and carries on when TI's SDK libraries do not build.
ninja -C "out/light-$BOARD" | tee "out/light-$BOARD.log"
grep -q 'EXEC FAILED' "out/light-$BOARD.log" && die "a step of TI's build failed; see EXEC FAILED above"
B=out/light-$BOARD/chip-$TIB-lighting-example
[ "$(arm-none-eabi-nm "$B.out" | grep -c RF_cmdIeee)" = 0 ] || die "the 2.4 GHz radio is in the image"
arm-none-eabi-size "$B.out"
python3 -I "$HERE/platform/make-flash-hex.py" "$B.mcubootloader.hex" "${B}_header.hex" "$OUT/light-$BOARD"
echo "wrote:"
(cd "$OUT" && sha256sum "light-$BOARD.hex" "light-$BOARD-blank-settings.hex")
