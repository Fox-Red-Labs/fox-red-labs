#!/bin/bash
# Fetch the CP/M programs the proof needs but the repository does not keep: ZEXDOC.COM and ZEXALL.COM, Frank Cringle's Z80
# instruction exerciser (GNU GPL), taken from RunCPM's own disk archive at the pinned commit 12fc57a1784b8fc97dae30eb5dffedccf098bbd5.
# Nothing here is committed; the files go to $DEST (default ./out-runcpm/fetched) and build.sh embeds them in the image it builds.
set -eu
DEST="${DEST:-$PWD/out-runcpm/fetched}"; mkdir -p "$DEST"
if [ ! -f "$DEST/ZEXDOC.COM" ] || [ ! -f "$DEST/ZEXALL.COM" ]; then
  rm -f "$DEST/A0.zip"
  curl -fsSL -o "$DEST/A0.zip" https://raw.githubusercontent.com/MockbaTheBorg/RunCPM/12fc57a1784b8fc97dae30eb5dffedccf098bbd5/DISK/A0.zip
  unzip -q -o -j "$DEST/A0.zip" 'A/0/ZEXDOC.COM' 'A/0/ZEXALL.COM' -d "$DEST"
  rm -f "$DEST/A0.zip"
fi
shasum -a 256 "$DEST/ZEXDOC.COM" "$DEST/ZEXALL.COM"
