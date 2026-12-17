#!/bin/bash
# Back up the LP-EM-CC2755P10 before any flash: main flash 0 to 0xE8000, CCFG and SCFG, each read twice and compared.
#   DSLITE=<path to UniFlash's dslite.sh> CCXML=<absolute path to the board's .ccxml> ports/zephyr-cc27xx/backup.sh <backup folder>
# Writes flash.bin (950,272 bytes), CCFG.bin (2,048) and SCFG.bin (1,024) in the folder. DSLite's length is in 32-bit words.
# The 96 kB above 0xE8000 (HSM firmware area) cannot be read by the debugger and is not part of the backup.
set -eu
: "${DSLITE:?set DSLITE to UniFlash's dslite.sh}"; : "${CCXML:?set CCXML to the absolute path of the board's .ccxml}"
B="${1:?usage: backup.sh <backup folder>}"; mkdir -p "$B"
read_twice() {  # name address words
  "$DSLITE" --mode memory -c "$CCXML" -r "$2,$3" -o "$B/$1.a" > /dev/null
  "$DSLITE" --mode memory -c "$CCXML" -r "$2,$3" -o "$B/$1.b" > /dev/null
  cmp "$B/$1.a" "$B/$1.b" || { echo "FAILED: two reads of $1 differ" >&2; exit 1; }
  mv "$B/$1.a" "$B/$1.bin"; rm "$B/$1.b"; echo "$1: $(wc -c < "$B/$1.bin" | tr -d ' ') bytes, read twice, identical"
}
read_twice flash 0x0 0x3A000
read_twice CCFG 0x4E020000 0x200
read_twice SCFG 0x4E040000 0x100
echo "OK: backed up to $B"
