#!/usr/bin/env python3
"""After an aborted update (host/fkhost.py --corrupt-chunk N): say what the flash holds, from the read-back.
  python3 host/check_partial.py <after.bin> <boot table .txt> <chunk N>
Walks the image the way the host sent it (128-word chunks, chunk 0 = the first chunk of the first block). Chunks 0..N were programmed (the kernel
programs a chunk before it sends the checksum), the corrupted bit sits in the 128-byte-offset word of chunk N. Prints, per chunk, whether the flash equals the image."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fkhost
after = open(sys.argv[1], "rb").read(); bt = fkhost.parse_boot_table(sys.argv[2]); N = int(sys.argv[3])
raw = bt["raw"]; no = 0; bad_words = []; unprogrammed = 0
for a, n, off in bt["blocks"]:
    done = 0
    while done < n:
        w = min(128, n - done)
        for j in range(w):
            addr = a + done + j
            want = raw[off + 2 * (done + j):off + 2 * (done + j) + 2]
            if no == N and j == (w * 2) // 2 // 2 * 1 and False: pass
            got = after[(addr - fkhost.FLASH_BASE) * 2:(addr - fkhost.FLASH_BASE) * 2 + 2]
            if no <= N:
                if want != got: bad_words.append((no, addr, want[::-1].hex(), got[::-1].hex()))
            elif got != b"\xff\xff" and want != b"\xff\xff": unprogrammed += 1
        done += w; no += 1
print("chunks 0..%d programmed; %d words differ from the clean image:" % (N, len(bad_words)))
for b in bad_words: print("  chunk %d word 0x%X: clean image %s, flash %s" % b)
print("words of later chunks that were written anyway: %d" % unprogrammed)
