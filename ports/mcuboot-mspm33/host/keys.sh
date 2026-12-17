#!/bin/bash
# Makes the TEST signing keys for this port: key A signs the images the bootloader trusts, key B is the "wrong key".
# TEST KEYS: generated for this port, never used for anything else, never committed (out/keys is ignored). The bootloader trusts the public half of A.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"; K="${KEYDIR:-$HERE/out/keys}"; IMGTOOL="${IMGTOOL:?set IMGTOOL to the imgtool command}"
mkdir -p "$K"
[ -f "$K/TEST-KEY-A.pem" ] || $IMGTOOL keygen -k "$K/TEST-KEY-A.pem" -t ecdsa-p256 >/dev/null
[ -f "$K/TEST-KEY-B-wrong.pem" ] || $IMGTOOL keygen -k "$K/TEST-KEY-B-wrong.pem" -t ecdsa-p256 >/dev/null 2>&1
echo "keys in $K"
