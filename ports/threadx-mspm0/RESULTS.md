# ThreadX on the LP-MSPM0L1306: full tables

All sizes are bytes from the linker maps in `logs/size.txt` (1 kB = 1,024 bytes). RAM includes the 256-byte interrupt stack. Cycles are at 32 MHz.

## Size

| Image | Flash | RAM | What |
|---|--:|--:|---|
| Kernel alone, 1 thread (`APP=min`) | 3,992 | 1,084 | ThreadX, one thread with a 256-byte stack, SysTick tick, no UART |
| Same, kernel trimmed (`TRIM=1`) | 3,416 | 1,028 | error checking, stack filling and redundant clearing off |
| The test image (`bash build.sh`) | 23,016 | 3,102 | 4 threads, mutex, queue, semaphore, event flags, performance counters, console and benchmarks |
| The test image, trimmed | 19,832 | 2,982 | not run |
| Ladder: upstream's options, system timer thread with its 1,024-byte stack | 23,976 | 4,350 | does not fit in 4,096; linked against 64 kB of RAM, never flashed |
| Ladder: the same with a 256-byte timer thread stack | 23,976 | 3,582 | links in 4 kB; not flashed |
| Ladder: the test image (timer work in the tick handler, no preemption threshold, no notify callbacks) | 23,016 | 3,102 | the one that ran |

Each thread costs a 176-byte block plus its stack; a mutex is 76 bytes, a queue 80, a semaphore 28, an event flags group 36 (`#MEM sizeof` lines in `logs/run1.txt`). In the test image the kernel and port code is 11,642 bytes (11.4 kB) and the test and console 9,124 bytes (8.9 kB).

## Speed, three runs

Best of three identical bests (range over runs 0 to 1 cycle). Counter TIMG0, 16 bits at the CPU clock, one timer read (3 cycles) included. "Worst" includes a tick landing inside the pass; "no tick" leaves those out.

| Test | Best | Worst | Worst, no tick | Average |
|---|--:|--:|--:|--:|
| `tx_thread_relinquish` round trip, two ready threads of equal priority (2 switches) | 544 | 661 | 549 | 547.8 |
| `tx_semaphore_put` to the first line of the higher-priority thread waiting | 389 | 503 | 390 | 391.2 |
| Interrupt entry: pend I2C1 (line 25) to the first line of its C handler | 44 | 137 to 155 | 44 | 44.1 to 44.2 |
| Interrupt to thread: pend to the first line of the thread woken by `tx_semaphore_put` in the handler | 477 | 589 | 478 | 479.1 to 479.2 |
| Semaphore ping-pong, per switch (batches of 40 round trips, 100 batches) | 498.2 | 502.9 | | 498.9 |

A batch is 80 switches: 39.9k cycles at best, 40,229 at worst. In microseconds: 8.5 per switch of the yield, 12.2 for the semaphore wake, 1.4 for interrupt entry, 14.9 for interrupt to thread, 15.6 per ping-pong switch (a put and a get).

## Second clock

The benchmarks run again with SysTick as the clock (`SYSTICK=1`, `logs/second-clock-run1..3.txt`). Bests: 543, 385, 44 and 477 cycles, within 4 cycles of the TIMG0 values (SysTick's read costs 2 cycles, TIMG0's 3). The ping-pong batch is longer than one SysTick period of 32k cycles and wrapped once: the logged best is 7,812 (run 1) or 7,813 (runs 2 and 3), plus 32,000 is 39,812 or 39,813, against 39,859 from TIMG0 (0.1 percent).

## Against other numbers

| Source | Yield, cycles per switch | Semaphore wake | Interrupt to thread | Note |
|---|--:|--:|--:|---|
| This port, ThreadX 6.5.2, `-O2`, error checking on | 272 | 389 | 477 | same chip, same timer |
| FreeRTOS V11.2.0 on this chip (`mspm0l1306/freertos/README.md`) | 199 to 250 (397 to 499 per round trip) | 527 to 615 | 559 to 651 | with and without asserts; TIMG0, a different build |
| ThreadX 6.5.2 on the LP-AM243's Cortex-R5F at 800 MHz (`ports/threadx-am243/README.md`) | 202.5 | | 1,353 median | ARM state, caches on; 360 cycles per switch in the semaphore ping-pong |

FreeRTOS switches faster here, ThreadX wakes a higher-priority thread faster from a semaphore or an interrupt. The builds differ in compiler options, asserts and timer reads, so this is not a one-change comparison. On the Cortex-R5F the same yield takes 202.5 cycles against 272 here, and 0.25 us against 8.5 us because of 800 MHz against 32 MHz.
