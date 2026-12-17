#!/bin/bash
# Host-side proof with dfu-util (macOS or Linux): list, detach, download v1, v2 and a near-slot-size file, refusals,
# interrupted download, upload and compare. Run it after the first image is on the board.
#   dfu_proof.sh <backchannel serial port> <probe serial> [runs]
# The probe serial is used only for the reset after an interrupted download. Needs dfu-util in PATH and the files from
# host/mkdfu.py in out/dfu/ (app-v1.dfu, app-v2.dfu, app-v3.dfu, app-v2-corrupt.dfu, app-v2-trunc.dfu).
# The board must be running either application. Prints one PASS or FAIL line per check. Raw dfu-util output goes to
# logs/dfu-util-<what>-run<N>.txt.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; D="$HERE/../out/dfu"; L="$HERE/../logs"; UART="$1"; PROBE="$2"; RUNS="${3:-3}"; W="$HERE/usbwatch.py"
command -v dfu-util >/dev/null || { echo "dfu-util not found in PATH"; exit 2; }
now() { python3 -c 'import time;print(time.time())'; }
fail=0; n=0
chk() { n=$((n+1)); if [ "$1" = 0 ]; then echo "  PASS $2"; else echo "  FAIL $2"; fail=$((fail+1)); fi; }
wait_pid() { python3 "$W" wait "$1" "${2:-8}"; }
detach() {  # application -> bootloader
  dfu-util -d cafe:4010 -e >/dev/null 2>&1; local o; o=$(wait_pid 4011); local rc=$?; chk $rc "detach: dfu-util -e, then the bootloader (cafe:4011) appears ($o)"; }
version_after() {  # expect the application with version $1 on the serial port
  wait_pid 4010 8 >/dev/null; local ok=$?
  local t; t=$(python3 "$W" uart "$UART" 3 | grep -c "app v$1 tick")
  [ $ok = 0 ] && [ "$t" -ge 1 ]; chk $? "application v$1 is running (cafe:4010 present, v$1 tick lines on the serial port)"; }
download() {  # <file> <log>: prints wall seconds; the device resets itself after the last status request, so a
  # "LIBUSB_ERROR_NO_DEVICE" at the very end is normal and the log text is checked instead of the exit status
  local s e; s=$(now); dfu-util -d cafe:4011 -a 0 -D "$1" > "$2" 2>&1; e=$(now)
  python3 -c "print(round($e-$s,2))"; }
echo "dfu-util: $(dfu-util -V | head -1)"
for r in $(seq 1 "$RUNS"); do
  echo "run $r"; fail=0; n=0
  dfu-util -l > "$L/dfu-util-list-run$r.txt" 2>&1; grep -q "Found Runtime: \[cafe:4010\]" "$L/dfu-util-list-run$r.txt"; chk $? "dfu-util -l lists the runtime interface cafe:4010"
  for v in 1 2 3; do
    detach
    dfu-util -l > "$L/dfu-util-list-dfu-run$r.txt" 2>&1; grep -q "Found DFU: \[cafe:4011\]" "$L/dfu-util-list-dfu-run$r.txt"; chk $? "dfu-util -l lists the bootloader cafe:4011"
    t=$(download "$D/app-v$v.dfu" "$L/dfu-util-download-v$v-run$r.txt")
    grep -q "Download done" "$L/dfu-util-download-v$v-run$r.txt" && grep -q "dfuMANIFEST, status(0)" "$L/dfu-util-download-v$v-run$r.txt"; chk $? "dfu-util -D app-v$v.dfu: Download done, manifest status 0"
    echo "  TIME download v$v: $t s wall for $(wc -c < "$D/app-v$v.dfu" | tr -d ' ') bytes (dfu-util start to exit)"
    # app-v3 is app-v1's code padded to near the slot size, so its tick lines say v1; its upload is compared below
    if [ "$v" = 3 ]; then version_after 1; else version_after "$v"; fi
  done
  detach
  U="$L/upload-scratch-run$r.bin"; rm -f "$U"; s=$(now)
  dfu-util -d cafe:4011 -a 0 -U "$U" > "$L/dfu-util-upload-v3-run$r.txt" 2>&1; e=$(now)
  cmp -s "$U" "$D/app-v3.dfu"; chk $? "upload of the near-slot-size image equals app-v3.dfu ($(wc -c < "$U" 2>/dev/null | tr -d ' ') bytes)"
  echo "  TIME upload v3: $(python3 -c "print(round($e-$s,2))") s wall"; rm -f "$U"
  detach
  download "$D/app-v2-corrupt.dfu" "$L/dfu-util-corrupt-run$r.txt" >/dev/null
  grep -q "status(7) = Programmed memory failed verification" "$L/dfu-util-corrupt-run$r.txt"; chk $? "corrupted file: dfu-util shows status(7) failed verification"
  sleep 1; python3 "$W" ids | grep -q 4011; chk $? "corrupted file: the bootloader stays (cafe:4011), no application started"
  download "$D/app-v2-trunc.dfu" "$L/dfu-util-trunc-run$r.txt" >/dev/null
  grep -q "status(2) = File is for this device but fails some vendor-specific test" "$L/dfu-util-trunc-run$r.txt"; chk $? "truncated file: dfu-util shows status(2)"
  sleep 1; python3 "$W" ids | grep -q 4011; chk $? "truncated file: the bootloader stays"
  # interrupted download: kill dfu-util about 0.8 s into the near-slot-size download, then reset the chip with the probe
  dfu-util -d cafe:4011 -a 0 -D "$D/app-v3.dfu" > "$L/dfu-util-interrupted-run$r.txt" 2>&1 &
  P=$!; sleep 0.8; kill $P; wait $P 2>/dev/null
  echo "  interrupted: dfu-util killed after 0.8 s; last progress: $(tr '\r' '\n' < "$L/dfu-util-interrupted-run$r.txt" | grep -o 'Download.*bytes' | tail -1 | grep -o '[0-9]* bytes$')"
  sleep 1; python3 "$W" ids | grep -q 4011; chk $? "interrupted download: the bootloader is still enumerated (cafe:4011)"
  "$HERE/ocd.sh" "$PROBE" 'reset run' > "$L/ocd-reset-interrupted-run$r.txt" 2>&1; sleep 1.5
  python3 "$W" ids | grep -q 4011; chk $? "interrupted download then reset: the bootloader runs (no half-written application started)"
  # recover by a full download and confirm a bootable image
  download "$D/app-v1.dfu" "$L/dfu-util-recover-run$r.txt" >/dev/null; version_after 1
  detach
  U="$L/upload-scratch-run$r.bin"; rm -f "$U"
  dfu-util -d cafe:4011 -a 0 -U "$U" > "$L/dfu-util-upload-run$r.txt" 2>&1
  cmp -s "$U" "$D/app-v1.dfu"; chk $? "upload (dfu-util -U) equals the downloaded file ($(wc -c < "$U" 2>/dev/null | tr -d ' ') bytes)"; rm -f "$U"
  dfu-util -d cafe:4011 -a 0 -D "$D/app-v1.dfu" > "$L/dfu-util-final-run$r.txt" 2>&1; version_after 1
  echo "run $r: $((n-fail)) of $n checks passed"
done
