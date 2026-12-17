#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Write a 128 kB raw image to main flash at 0 with DSLite and read it back through the same tool's verify.
#   flash.sh <image.bin> <ccxml for your debug probe>
# DSLITE defaults to the UniFlash 9.6.0 install folder. Never mass-erases; -e erases the main flash before the write.
set -eu
IMG="$1"; CCXML="$2"; DSLITE="${DSLITE:-/Applications/ti/uniflash_9.6.0/dslite.sh}"
exec "$DSLITE" --mode flash -c "$CCXML" -e -f -v "$IMG,0x0"
