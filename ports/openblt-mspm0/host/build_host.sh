#!/bin/bash
# Builds OpenBLT's own host tool, BootCommander, on macOS from the unchanged upstream sources (LibOpenBLT + BootCommander/main.c), with two build-line workarounds
# and no source edit: a stub for the SocketCAN interface (host/can_stub.c) and -D__time_t=time_t for netaccess.c. Needs clang and libusb (Homebrew).
# Usage: host/build_host.sh <openblt source folder> <output folder>
set -eu
SRC="${1:?openblt source folder}"; OUT="${2:?output folder}"; HERE="$(cd "$(dirname "$0")" && pwd)"
S="$SRC/Host/Source"; L="$S/LibOpenBLT"; P="$L/port/linux"; mkdir -p "$OUT"
clang -O2 -std=gnu99 -w -DPLATFORM_LINUX -DPLATFORM_64BIT -D_FILE_OFFSET_BITS=64 -D__time_t=time_t -I"$L" -I"$P" -I"$P/canif/socketcan" -I/opt/homebrew/include/libusb-1.0 \
  "$L"/*.c "$P"/critutil.c "$P"/netaccess.c "$P"/serialport.c "$P"/timeutil.c "$P"/usbbulk.c "$P"/xcpprotect.c "$HERE/can_stub.c" "$S/BootCommander/main.c" \
  -L/opt/homebrew/lib -lusb-1.0 -ldl -o "$OUT/BootCommander"
echo "built $OUT/BootCommander"
