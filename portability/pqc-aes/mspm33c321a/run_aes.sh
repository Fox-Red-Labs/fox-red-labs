#!/bin/bash
# Flash a build_aes.sh image to the LP-MSPM33C321A, read its result struct from RAM, and print the cycles per byte, N times.
#   FRL_PROBE=<your probe's serial> ./run_aes.sh <image folder> [runs=3]
# <image folder> is build_aes.sh's output (image.out and image.map). The image runs at 32 MHz and times AES-256 ECB (hardware AESADV
# against tiny-AES-c); the struct ar2 reads 0xAE5B0001 in its first word when it is done. The 1 kB hardware row with the key
# loaded inside the timing is the one the results table stores. Does not restore the board: put your own firmware back with frl.
# Builds, not run from this copy: not run since the probe and tool lookup were added.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
D="${1:?image folder}"; N="${2:-3}"
[ -f "$D/image.out" ] || { echo "no $D/image.out: run build_aes.sh mspm33c321a first"; exit 4; }
[ -n "${FRL_PROBE:-}" ] || { echo "set FRL_PROBE=<probe serial> (python3 tools/frl/frl.py detect lists it)"; exit 2; }
for k in $(seq 1 "$N"); do
  python3 "$HERE/read_ram.py" "$D/image.out" 60 --until ar2=0xAE5B0001 ar2:44 | python3 -c "
import sys
t = sys.stdin.read(); print(t.strip())
for line in t.splitlines():
    if line.startswith('ar2 @'):
        w = [int.from_bytes(bytes.fromhex(line.split(': ')[1])[i:i+4], 'little') for i in range(0, 44, 4)]
        n = ['magic','cpu_hz','bad','hw16_keyin','hw16_keyout','sw16_keyin','sw16_keyout','hw1k_keyin','hw1k_keyout','sw1k_keyin','sw1k_keyout']
        print(dict(zip(n, w))); print('hardware, 1 kB, key inside: %.2f cycles per byte at %d MHz' % (w[7] / 1024, w[1] // 10**6))
"
done
