# ChibiOS on the LP-AM13E230: all measurements

Terms: [vocab](../../docs/vocab.md), [README](README.md). **DWT** is the Arm core's cycle counter; **BASEPRI** is the register that masks interrupts below a priority. 1 kB = 1,024 bytes. Every number comes from a kept log. Checked 2026-12-14.

## Speed against ChibiOS's published result

The comparison is ChibiOS's own report `doc/quality/rt/unittest/rt-stm32g4-170mhz-gcc-fpu.txt` in the 21.11.5 source (STM32G4 Nucleo, Cortex-M4F at 170 MHz, GCC 14.2.1, tickless, `-O2` with link-time optimization; a copy is in `third-party/chibios/doc/quality/rt/unittest/`). Scores are per second, so per MHz divides by the clock. The two chips differ in core, compiler, flash and tick mode; the table shows what this port gives, not a verdict on either chip. Source: `logs/compare-g4.txt`; the score lines were identical in the 3 runs.

| Benchmark (test case) | AM13 200 MHz | per MHz | G4 170 MHz | per MHz | Ratio |
|---|---|---|---|---|---|
| Context switch (12.4) | 2,232,392 | 11,162 | 1,832,880 | 10,782 | 1.04 |
| Messages (12.1) | 730,909 | 3,655 | 739,123 | 4,348 | 0.84 |
| Thread create and exit, full cycle (12.5) | 487,659 | 2,438 | 438,139 | 2,577 | 0.95 |
| Mass reschedule (12.7) | 225,437 | 1,127 | 215,189 | 1,266 | 0.89 |
| Round-robin reschedule (12.8) | 1,450,180 | 7,251 | 1,295,220 | 7,619 | 0.95 |
| Virtual timers set and reset (12.9) | 2,960,302 | 14,802 | 1,240,926 | 7,300 | 2.03 |
| Semaphore wait and signal (12.10) | 4,666,660 | 23,333 | 7,727,236 | 45,454 | 0.51 |
| Mutex lock and unlock (12.11) | 2,935,812 | 14,679 | 2,297,288 | 13,513 | 1.09 |

- **Semaphores, half the per-MHz rate.** A rebuild with `-flto` scored 3,521,816 (`logs/compare-g4-lto.txt`), so missing inlining is not the cause. A cycle count with the core's DWT counter agrees with the benchmark: 41.5 cycles for one wait and signal, 66.8 for one mutex lock and unlock, and 2.1 for two writes to BASEPRI (`MICRO` line, `logs/rt3.txt`). Why the pair takes 41 cycles is not found.
- **Virtual timers, twice the per-MHz rate.** The published run is tickless and this build is periodic. Whether that is the cause was not tested.
- **Messages, lower than the 0.8 to 1.0 million written down before the runs** (`EXPECTATION.txt`): 730,909 per second, 9 percent below the lowest figure.

RAM footprint lines of test 12.12 (`logs/rt3.txt`): 144 bytes for the OS, 76 per thread, 24 per timer, 12 per semaphore, 16 per mutex, 8 per condition variable, 4 per event source, 20 per event listener and 40 per mailbox. The published report has 136 and 72 for the first two and the same for the rest.

## Size

| Image | Flash | RAM | Log |
|---|---|---|---|
| Stage 1, `-O2` | 44.5 kB | 20.8 kB | `logs/size-rt.txt` |
| Stage 1, `-O2 -flto` | 58.5 kB, 14.1 kB more | 20.8 kB | `logs/size-rt-lto.txt` |
| Stage 2, `-O2` | 45.7 kB | 21.4 kB | `logs/size-hal.txt` |

RAM is mostly buffers set by the build: an 8 kB kernel heap, a 4 kB main-thread stack and a 4 kB main stack (`logs/sections.txt`).

Flash by part, stage 1 (`logs/size-by-part-rt.txt`):

| Part | Size |
|---|---|
| Test suite | 24.9 kB |
| Kernel, oslib and port | 6.8 kB |
| HAL core and chprintf | 3.0 kB |
| libc | 3.0 kB |
| This port's main, board and SysConfig code | 2.5 kB |
| HAL port for the chip | 480 B |
| SDK libraries | 2.4 kB |

The parts add up to 43.2 kB, which is 1.3 kB less than the 44.5 kB image. The gap is not explained.

## Kernel clock

The kernel clock runs 351 ppm slow against the Mac clock: a line fit of 33 lines over 320 s, inside 0.1 percent (`logs/rt-clock.txt`, taken with the first build of the same kernel).

## Boot time

The first console line came within 0.21 s of the reset request (`logs/rt1.txt`, `logs/rt-lto1.txt`); in the other runs the timestamp read 0.00, so 0.21 s is an upper bound.
