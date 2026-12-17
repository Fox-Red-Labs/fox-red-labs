#!/bin/bash
# Run the NONMAIN checker on the kept samples, three times, with mutation, diff and map tests.
# Writes one log per run into logs/, and the full report of every sample into logs/report-<sample>.txt. Reads files only; touches no board.
cd "$(dirname "$0")/.." || exit 1
C=host/nonmain_check.py; fail=0
ok() { if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1 (got $2, want $3)"; fail=$((fail+1)); fi; }
for f in samples/*.bin samples/*.hex; do
 python3 $C "$f" > logs/report-$(basename "${f%.*}").txt; echo "exit $?" >> logs/report-$(basename "${f%.*}").txt
done
python3 $C --diff samples/live-nonmain-8k.bin samples/proposed-8k.bin > logs/report-diff-live-vs-proposal.txt
for run in 1 2 3; do
 L=logs/check-run$run.txt; : > $L
 {
  t0=$(python3 -c 'import time;print(time.time())')
  python3 $C samples/live-nonmain-8k.bin > /dev/null; ok "live board NONMAIN exit 0" $? 0
  python3 $C samples/live-nonmain-8k.bin | grep -q "CRC .*matches"; ok "live BCR CRC matches" $? 0
  python3 $C samples/live-nonmain-8k.bin | grep -c "CRC .*matches" | { read n; ok "live both CRCs match" $n 2; }
  python3 $C samples/proposed-8k.bin | grep -q "sectors 0-31 protected"; ok "proposal shows sectors 0-31 protected" $? 0
  python3 $C samples/flashctl_nonmain_memory_write.hex > /dev/null; ok "flashctl example exit 0 (same as chip)" $? 0
  python3 $C samples/aesadv_gcm_128_enc_dec.hex | grep -q "customer secure code exists"; ok "aesadv 128: CSC on" $? 0
  python3 $C samples/aesadv_gcm_auto_128_enc_dec.hex | grep -q "customer secure code exists"; ok "aesadv auto: CSC on" $? 0
  python3 $C samples/customer_secure_code.hex | grep -q "WARN  Flash bank swap policy on"; ok "customer_secure_code: bank swap flagged" $? 0
  python3 $C samples/debug_unlock_L2_s.hex | grep -q "Debug access level above 0"; ok "debug_unlock_L2: level 2 flagged" $? 0
  # mutations: flip one bit in the BCR or BSL; the CRC check must fail and the exit code must be 2
  for off in 6150 6200 7170; do   # 0x1806 SWDP_MODE, 0x1838 (password word), 0x1C02 (BSL pin byte)
    python3 - $off <<'PY'
import sys; o=int(sys.argv[1]); d=bytearray(open("samples/live-nonmain-8k.bin","rb").read()); d[o]^=1
open("logs/.mut.bin","wb").write(d)
PY
    python3 $C logs/.mut.bin > /dev/null; ok "one bit flipped at byte $off: exit 2" $? 2
  done
  rm -f logs/.mut.bin
  # lockout: debug off, mass erase off, factory reset off, with a valid CRC
  python3 - <<'PY'
import struct, zlib
d=bytearray(open("samples/live-nonmain-8k.bin","rb").read())
b=0x1800
struct.pack_into("<H",d,b+4,0x5522); struct.pack_into("<H",d,b+6,0x5522)
struct.pack_into("<H",d,b+20,0x5522); struct.pack_into("<H",d,b+22,0x5522)
struct.pack_into("<I",d,b+332,(zlib.crc32(bytes(d[b:b+332]))&0xffffffff)^0xffffffff)
open("logs/.lock.bin","wb").write(d)
PY
  python3 $C logs/.lock.bin | grep -q "ERROR Debug off AND mass erase off AND factory reset off"; ok "lockout combination flagged ERROR" $? 0
  python3 $C logs/.lock.bin > /dev/null; ok "lockout exit 2" $? 2
  rm -f logs/.lock.bin
  python3 $C --diff samples/live-nonmain-8k.bin samples/proposed-8k.bin | tail -1 | grep -q "^2 fields differ"; ok "diff live vs proposal: 2 fields (as the write-protection run measured: 8 bytes)" $? 0
  python3 $C --map ../trustzone-mspm33/logs/ns.map | tail -1 | grep -q "leaves NONMAIN alone"; ok "map of the TrustZone port leaves NONMAIN alone" $? 0
  printf '   BCR_CONFIG   80101800   00000150   00000150  RWIX\n   BSL_CONFIG   80101c00   00000050   00000000  RWIX\n' > logs/.m.map
  python3 $C --map logs/.m.map | tail -1 | grep -q "WRITES NONMAIN"; ok "synthetic map with BCR_CONFIG used: flagged" $? 0
  python3 $C --map logs/.m.map > /dev/null; ok "synthetic map exit 1" $? 1
  rm -f logs/.m.map
  python3 $C --map ../trustzone-mspm33/logs/ns.map | grep -q "no NONMAIN region"; ok "TrustZone map: no NONMAIN region at all" $? 0
  python3 $C samples/does-not-exist.bin > /dev/null 2>&1; ok "missing file exit 2" $? 2
  t1=$(python3 -c 'import time;print(time.time())')
  python3 -c "print('elapsed for the checks above: %.2f s'%($t1-$t0))"
 } >> $L 2>&1
 echo "run $run: $(grep -c ^PASS $L) PASS, $(grep -c ^FAIL $L) FAIL" | tee -a logs/check-summary.txt
done
exit $fail
