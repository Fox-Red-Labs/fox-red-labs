# Mbed TLS 3.6.8 on the LP-MSPM0L2228: all measurements

Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. Times are for a nominal 32 MHz; the board's clock runs 0.842 percent fast against the Mac (`logs/run-clock.json`), so true times are 0.84 percent shorter. Rows for the results database are in `RESULTS-ROWS.csv`.

## Size at `-Os`, 12 kB heap, 6 kB stack

| Item | Bytes | kB | Log |
|---|---|---|---|
| Flash | 71,864 | 70.2 (27.4 percent of 256 kB) | `logs/size.txt` |
| RAM | 23,797 | 23.2 | `logs/size.txt` |
| Static RAM | 5,365 | 5.2 | `logs/size.txt` |
| Heap peak | 3,432 | 3.4 | `logs/run2-summary.json` |
| Stack peak | 2,704 | 2.6 | stack free minimum 3,440 of 6,144 in each run |
| Flash at `-O2` | 108,696 | 106.1 (51 percent more than `-Os`) | `logs/size-O2.txt` |

## Heap ladder (`-Os`, 3.5 kB stack)

| Heap | RAM | Result | Log |
|---|---|---|---|
| 4 kB | 12.7 kB | `RESULT 18/22`, 4 failures with `rc=-16`, heap peak 2.6 kB | `logs/ladder-heap4096-stack3584-stdout.txt`, `logs/size-tight.txt` |
| 6 kB | 14.7 kB | `RESULT 23/23` | `logs/ladder-heap6144-stdout.txt`, `logs/ladder-heap6144-size.txt` |
| 8 kB | 16.7 kB | `RESULT 23/23` | `logs/ladder-heap8192-stdout.txt`, `logs/ladder-heap8192-size.txt` |

Flash is 71,864 to 71,880 B (70.2 kB) on every rung.

## Library self-tests ("passed" lines per run)

SHA-256 3, AES 12, GCM 72, CCM 3, big numbers 5, elliptic curves 3, CTR_DRBG 2, entropy 1: 101 in each of 3 runs, no "failed" line (`logs/run1-summary.json`, `logs/run2-summary.json`, `logs/run3-summary.json`).

## Timings (ticks of the 32 MHz SysTick, from `ticks_each` in the summaries)

| Operation | Run 1 | Run 2 | Run 3 | Median | Spread |
|---|---|---|---|---|---|
| SHA-256 of 1 kB, mean of 20 | 195,423 | 195,426 | 195,424 | 6.11 ms, 191 cycles a byte | 0.002 percent |
| AES-128-GCM of 1 kB, mean of 10 | 829,148 | 829,149 | 829,148 | 25.9 ms, 810 cycles a byte | 0.0001 percent |
| ECDSA sign, mean of 3 | 21,253,276 | 21,250,614 | 21,249,443 | 664 ms | 0.02 percent |
| ECDSA verify, mean of 3 | 74,521,450 | 74,327,327 | 74,228,756 | 2.32 s | 0.4 percent |
| ECDHE one side, mean of 3 | 35,000,362 | 34,987,418 | 35,001,095 | 1.09 s | 0.04 percent |

At `-O2` (`logs/O2-summary.json`): SHA-256 6.03 ms, GCM 20.3 ms, sign 720 ms, verify 2.50 s, ECDHE 1.18 s.

## TRNG, 256 words per run

| Run | Ones in 8,192 bits | Repeated words | SysTick ticks a word |
|---|---|---|---|
| 1 | 4,082 | 0 | 277 |
| 2 | 4,113 | 0 | 277 |
| 3 | 4,003 | 0 | 277 |

Source: the `trng` line in each `logs/run?-summary.json`.

## Expected against measured

See the table in `README.md`; the expectation is `EXPECTATION.txt`. The cause of the gap is not explained.
