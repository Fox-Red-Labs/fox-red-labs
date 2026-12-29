# wolfCrypt on the LP-MSPM33C321A: every measurement

Three runs of each build, one reset before each. Speeds are wolfCrypt's own benchmark (1,024-byte blocks, at least 1 s each, -O2). Cycles come from the chip's cycle counter, so cycles per byte do not depend on the clock's accuracy; KiB/s and ms use the nominal clock and read about 0.6 percent low against real time. Sizes use 1 kB = 1,024 bytes. Rows for the results database are in `RESULTS-ROWS.csv`.

Terms: [vocab](../../docs/vocab.md).

| What | 32 MHz, C | 32 MHz, SP assembly | 160 MHz, C | Source |
|---|---|---|---|---|
| `wolfcrypt_test` | 49 of 49 lines pass, 3 of 3 runs | 49 of 49, 3 of 3 | 49 of 49, 3 of 3 | `logs/<build>-run1.json` to `-run3.json` |
| Flash (whole image) | 449.1 kB | 444.2 kB | 449.8 kB | `logs/c-32-size.txt`, `asm-32-size.txt`, `c-160-size.txt` |
| Static RAM (.data and .bss) | 2.1 kB | 2.1 kB | 2.1 kB | size files: .bss minus the 48 kB heap and 24 kB stack reserved |
| Heap high-water (of 48 kB) | 11.4 kB | 4.9 kB | 11.4 kB | `FRL MEM` line in each run log |
| Stack high-water (of 24 kB) | 3.5 kB | 6.2 kB | 3.5 kB | `FRL MEM` line in each run log |
| SHA-256 | 405 KiB/s, 77.1 cycles a byte | same | 1,677 KiB/s, 93.2 cycles a byte | `logs/c-32-run1.txt`, `c-160-run1.txt` |
| AES-128-GCM encrypt | 306 KiB/s, 102.2 cycles a byte | same | 1,079 KiB/s, 144.8 cycles a byte | same |
| AES-128-CBC encrypt | 602 KiB/s, 51.9 cycles a byte | same | 1,910 KiB/s, 81.8 cycles a byte | same |
| ChaCha20-Poly1305 encrypt | 739 KiB/s | same | 2,792 KiB/s | same |
| ECDSA P-256 sign | 77.7 ms (2.49 M cycles) | 45.4 ms (1.45 M cycles) | 22.0 ms (3.51 M cycles) | `logs/c-32-run1.txt`, `asm-32-run1.txt`, `c-160-run1.txt` |
| ECDSA P-256 verify | 122.9 ms (3.93 M cycles) | 50.0 ms (1.60 M cycles) | 35.9 ms (5.75 M cycles) | same |
| ECDHE P-256 agree | 112.6 ms | 48.5 ms | 33.3 ms | same |
| Ed25519 sign / verify | 27.8 ms / 63.2 ms (0.89 M / 2.02 M cycles) | same | 8.4 ms / 19.5 ms | same |
| TRNG check (256 words, 8,192 bits; ones per run 1, 2, 3) | 4,090, 4,117, 4,112 | 4,049, 4,045, 4,194 | 4,156, 4,107, 4,099 | `FRL TRNG` line of each run log; the `ARM=1` build gave 4,108, 4,012, 4,078 |
| Clock against the Mac | board runs 0.59 percent fast (5,926 ppm, the median of 5,843, 5,926 and 6,088; 140 stamps over 406 s) | | 0.58 percent fast (5,768 ppm, the median of 5,741, 5,768 and 5,836) | `logs/c-32-grade1.txt` to `-3.txt`, `logs/c-160-grade1.txt` to `-3.txt` |

Reading the table. Cycles per byte are higher at 160 MHz than at 32 MHz for the same C code, because the flash needs 2 wait states at 160 MHz (0 at 32 MHz); the speed-up is 4.1 times for SHA-256, not 5. The SP assembly changes only the P-256 code: sign is 1.7 times and verify 2.5 times faster, with 4.9 kB less flash. The SHA and AES lines are the same because they are C in both builds.

## Thumb-2 assembly build (`ARM=1`)

The image builds (439.6 kB, `logs/asm-32-armasm-size.txt`) and the benchmark shows SHA-256 at 675 KiB/s (46.2 cycles a byte), ChaCha20-Poly1305 at 1,000 KiB/s and Ed25519 sign in 12.1 ms (`logs/asm-32-armasm-run1.txt`). `wolfcrypt_test` stops at the GMAC test after 28 algorithms pass, in 3 of 3 runs (`GMAC     test failed!`, `error L=22679`, line 35 of each run log), so these numbers are not validated and are not result rows apart from one `failed` row.


## Odd results, not explained

- Ed25519 verify at 160 MHz reads 19.9, 19.5 and 19.4 ms in runs 1 to 3 (2.6 percent apart); the other rows agree within 0.2 percent. No cause was found (`logs/c-160-run1.txt` to `-run3.txt`).
- Run 3 at 160 MHz lost its TRNG seed in the last benchmark row (`logs/c-160-run3.txt` lines 207 to 210; see the README), so the benchmark is complete in 2 of 3 runs at 160 MHz. The 160 MHz speeds above are from run 1.
- The grade files count 63 or 73 benchmark rows: 63 in `logs/c-32-grade1.txt` to `-3.txt` and `c-160-grade1.txt`, `-2.txt`, 73 in `c-160-grade3.txt` and the `asm-32` grade files. The raw run logs hold the ECC and Ed25519 lines in every run; why the grader's count differs was not looked into.
