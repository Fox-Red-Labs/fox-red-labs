#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
#
# Builds OpenThread's Linux border router (ot-br-posix: otbr-agent and ot-ctl) for the S1G
# band, plus a simulated S1G radio co-processor for check-otbr.sh. For Linux or WSL, no root.
#
#   build-otbr.sh
#
# Variables: OTBR_DIR   ot-br-posix checkout; cloned from GitHub if missing (~/ot-br-posix-subg)
#            OTBR_OUT   finished files                                      (out/ beside this script)
# Needs git, CMake 3.13 or later, Ninja, a C++17 compiler and Python 3. The script writes
# only inside those two folders. mDNS is OpenThread's own, so no Avahi; D-Bus, the web page,
# the REST server, TREL and NAT64 are off, because each needs system packages or IPv4.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${OTBR_DIR:-$HOME/ot-br-posix-subg}
OUT=${OTBR_OUT:-$HERE/out}
WANT=83f43f296a8b   # ot-br-posix main, 2026-12-04; its openthread submodule is c48b28891cc2
CONFIG=$HERE/openthread-core-otbr-subg-config.h
OT=$SRC/third_party/openthread/repo

die() { echo "build-otbr.sh: $*" >&2; exit 2; }

[ -f "$HERE/../openthread-core-subg-config.h" ] || die "openthread-core-subg-config.h is not in the folder above"
if [ ! -d "$SRC/.git" ]; then
  git clone https://github.com/openthread/ot-br-posix.git "$SRC"
  git -C "$SRC" checkout -q "$WANT"
  git -C "$SRC" submodule update --init --recursive
fi
case $(git -C "$SRC" rev-parse HEAD) in $WANT*) ;; *) die "$SRC is not at $WANT" ;; esac

# OpenThread's simulated radio accepts channels 11 to 26 only. Let it follow the configured
# band. Only the simulated co-processor uses this file; otbr-agent does not.
python3 -I - "$OT/examples/platforms/simulation/radio.c" <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
old = ("#define SIM_RADIO_CHANNEL_MIN OT_RADIO_2P4GHZ_OQPSK_CHANNEL_MIN\n"
       "#define SIM_RADIO_CHANNEL_MAX OT_RADIO_2P4GHZ_OQPSK_CHANNEL_MAX\n")
new = ("#if OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_SUPPORT\n"
       "#define SIM_RADIO_CHANNEL_MIN OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MIN\n"
       "#define SIM_RADIO_CHANNEL_MAX OPENTHREAD_CONFIG_PLATFORM_RADIO_PROPRIETARY_CHANNEL_MAX\n"
       "#else\n" + old + "#endif\n")
if new not in s:
    if s.count(old) != 1:
        sys.exit("simulation radio.c is not what this script expects")
    open(p, "w").write(s.replace(old, new))
PY

COMMON=(-GNinja -DCMAKE_BUILD_TYPE=Release "-DOT_PROJECT_CONFIG=$CONFIG" -DOT_COMPILE_WARNING_AS_ERROR=OFF -DBUILD_TESTING=OFF)
cmake -S "$OT" -B "$SRC/build-subg-sim" "${COMMON[@]}" -DOT_PLATFORM=simulation \
  -DOT_RCP=ON -DOT_FTD=OFF -DOT_MTD=OFF -DOT_APP_CLI=OFF -DOT_APP_NCP=OFF -DOT_APP_RCP=ON
ninja -C "$SRC/build-subg-sim" ot-rcp
cmake -S "$SRC" -B "$SRC/build-subg" "${COMMON[@]}" \
  -DOTBR_DBUS=OFF -DOTBR_WEB=OFF -DOTBR_REST=OFF -DOTBR_NOTIFY_UPSTART=OFF \
  -DOTBR_MDNS=openthread -DOTBR_TREL=OFF -DOTBR_NAT64=OFF -DOTBR_POWER_CALIBRATION=OFF \
  -DOTBR_VENDOR_NAME=SubG -DOTBR_PRODUCT_NAME=SubG-BR
ninja -C "$SRC/build-subg" otbr-agent ot-ctl

mkdir -p "$OUT"
cp "$SRC/build-subg/src/agent/otbr-agent" "$SRC/build-subg/third_party/openthread/repo/src/posix/ot-ctl" "$OUT/"
cp "$SRC/build-subg-sim/examples/apps/ncp/ot-rcp" "$OUT/ot-rcp-sim"
echo "wrote otbr-agent, ot-ctl and ot-rcp-sim to $OUT"
