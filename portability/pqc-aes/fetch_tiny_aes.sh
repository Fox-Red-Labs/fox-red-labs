#!/bin/bash
# Fetch tiny-AES-c (kokke, Unlicense) at the commit the AES rows used, into $AES_VENDOR (default ./out/vendor/tiny-AES-c).
# Needs network and git. Prints the folder. Nothing here touches a board.
set -e
D="${AES_VENDOR:-$PWD/out/vendor}/tiny-AES-c"; REF=23856752fbd139da0b8ca6e471a13d5bcc99a08d
if [ ! -f "$D/aes.c" ] || [ "$(git -C "$D" rev-parse HEAD 2>/dev/null)" != "$REF" ]; then
  rm -rf "$D"; mkdir -p "$D"
  git -C "$D" init -q; git -C "$D" remote add origin https://github.com/kokke/tiny-AES-c
  git -C "$D" fetch -q --depth 1 origin "$REF"; git -C "$D" checkout -q FETCH_HEAD
fi
echo "$D"
