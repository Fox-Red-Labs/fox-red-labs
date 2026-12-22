<!-- experiment
id: E377
board: AUDIO-AM275-EVM
date: 2026-12-20
status: works
reached: board
line: The EVM's 64 MB HyperRAM reads at 70 MB/s and writes at 113 MB/s from R5F0-0, with 716 ns per dependent load, about 6 times slower than on-chip SRAM. From C7x0 with the SDK example's memory map, a 32-bit read loop gets only 11 MB/s because the region is not cached there, while memcpy moves 72 MB/s in and 117 MB/s out. Every run passed its data check, 3 of 3 on each core.
stop: none
page: none
-->
# How fast is the AM2754 EVM's 64 MB HyperRAM from the R5F and the C7x?

Terms: [vocab](../vocab.md) (HyperRAM, HyperBus, SRAM, cache line). 1 kB = 1,024 bytes, 1 MB = 1,024 kB. Code and images: `am275-evm/hyperram-bandwidth/`.

## Question

The AM275x has no DDR controller. The AUDIO-AM275-EVM carries 64 MB of HyperRAM on the FSS1 HyperBus at 0x68000000. How fast is it to read, write and copy from R5F0-0 and from C7x0, how long is a random read, and how does it compare with on-chip SRAM in the same program?

## What is public

- MCU+ SDK 12.01.00.28 examples `board/hyperRam/hyperRam_perf` (R5F0-0 and C7x0, FreeRTOS) and `hyperRam_xip_benchmark`. We keep `hyperRam_perf` and call our measurement, `hyperRam_bw.c`, before its own test.
- AM275x TRM, FSS1 HyperBus chapter: up to 166 MHz DDR on an 8-bit bus, so about 332 MB/s peak.

## Expectation (before any run, low confidence)

- R5F0-0 cache-cold read from HyperRAM: 40 to 150 MB/s (32-byte line fills); write with write-back: 20 to 100 MB/s; HyperRAM to SRAM memcpy 30 to 120 MB/s.
- C7x0 (64-byte lines): read 60 to 200 MB/s; write 30 to 120 MB/s.
- On-chip SRAM, same program: R5F 300 to 900 MB/s cache-cold read; C7x0 600 to 2,000 MB/s.
- Random dependent 32-bit read, cache-cold: 250 to 700 ns from the R5F, 200 to 600 ns from the C7x.
- Small sizes (4 kB, 32 kB) warm rows: cache speed, several times the cold rows.
- HyperRAM 5 to 20 times slower than SRAM.

## What happened (2026-12-21)

Three runs per core, each from a clean start, loaded and run from RAM. Every run printed `FRL CHECK ... hyperram_readback_4k ok` and `FRL END ... fails=0 PASS`. Each timed case runs for at least 100 ms. The spread over the three runs is under 1.5 percent on every row and under 0.2 percent on all but four.

128 kB blocks, median of 3 runs, MB/s:

| Operation | R5F0-0 | C7x0 |
|---|---:|---:|
| Read HyperRAM, cache invalidated first | 70.4 | 11.2 |
| Read HyperRAM, 4 kB warm | 1,493 | 11.1 |
| Write HyperRAM, written back | 112.6 | 30.3 |
| memcpy HyperRAM to SRAM | 68.3 | 72.1 |
| memcpy SRAM to HyperRAM | 69.7 | 116.6 |
| memcpy HyperRAM to HyperRAM | 43.8 | 64.5 |
| Read on-chip SRAM | 452.5 | 1,948 |
| Write on-chip SRAM | 913.2 | 4,003 |
| Random dependent read, HyperRAM, ns per load | 716 | 460 |

HyperRAM reads and writes give the same rate within 1 percent at 4 kB, 32 kB, 128 kB and 1 MB; copies at 4 and 32 kB are up to 17 percent slower than at 128 kB. Rows: `am275-evm/hyperram-bandwidth/RESULTS-ROWS.csv`. Logs: `am275-evm/logs/hyperram-r5f-1.txt` to `-3.txt`, `am275-evm/logs/hyperram-c7x-1.txt` to `-3.txt`.

Against the expectation:

- R5F0-0 read 70 MB/s and copy 68 to 70 MB/s are inside the expected ranges. Write is 113 MB/s, above the expected 20 to 100. A random read takes 716 ns, just over the expected 700. HyperRAM reads 6.4 times slower than SRAM, inside 5 to 20.
- The R5F's MPU entry for the region (`HYPERRAM_REGION`, 0x68000000, 64 MB, TEX 5, "CUSTOM") is cached: the warm 4 kB read runs at 1,493 MB/s, 21 times the cold read.
- C7x0 read is 11 MB/s against the expected 60 to 200, and the warm read equals the cold read. With the example's MMU entry (`HYPERRAM_REGION`, attribute MAIR6) the region is not cached on the C7x, so each 32-bit load is its own bus access. A memcpy, which uses wide loads, moves 72 MB/s in and 117 MB/s out. C7x0 SRAM read is 1,948 MB/s, inside 600 to 2,000.
- C7x0 write is 30 MB/s, at the bottom of the expected range. The random read is 460 ns, inside 200 to 600.

Is HyperRAM usable as the missing DDR? For streaming buffers, yes: 70 MB/s is about 48 times an 8-channel, 32-bit, 48 kHz stream, and copies run at that rate from either core. For code, random access or a C7x working set, no: each miss costs 0.5 to 0.7 us, and the C7x needs a cacheable mapping or block copies to SRAM to get more than 11 MB/s.

## If you see this

- A C7x loop over HyperRAM data runs at about 11 MB/s: the SDK example maps the region as not cached on the C7x. Copy blocks into SRAM with memcpy (72 MB/s) or a DMA, or change the region's MMU attribute and handle cache coherence yourself.
- A run stops with no `FRL END`: the HyperRAM did not answer in `Board_driversOpen`. Not seen in these runs.
