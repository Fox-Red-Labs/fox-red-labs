# Eclipse ThreadX 6.5.2 on the LP-MSPM0L1306: 17 checks, 4 threads in 3.0 kB of RAM

Yes. Eclipse ThreadX 6.5.2 runs on the LP-MSPM0L1306 (Cortex-M0+, 32 MHz, 64 kB of flash, 4 kB of RAM) with no change to its source. Four threads, a mutex, a queue, a semaphore and an event flags group take 22.5 kB of flash and 3.0 kB of RAM. A host script passes 17 of 17 checks in each of 3 runs.

| What | Number | Source |
|---|---|---|
| Test image | 22.5 kB flash, 3.0 kB RAM (includes a 256-byte interrupt stack) | `logs/size.txt` |
| ThreadX with one sleeping thread | 3.9 kB flash, 1.06 kB RAM | `logs/size.txt` |
| Switch between two ready threads of equal priority | 272 cycles (8.5 us) | `logs/run1.txt` |
| Interrupt wakes a higher-priority thread | 477 cycles (14.9 us) | `logs/run1.txt` |
| Semaphore put wakes a higher-priority thread | 389 cycles (12.2 us) | `logs/run1.txt` |
| Tick against the Mac, 328 s | 1,005.42 Hz (+0.542 percent) | `logs/run1.txt` |

**Upstream:** Eclipse ThreadX, tag `v6.5.2.202603b_rel`, commit `b2868c3d2849aab95d04cedcf8885d3f81798c86`, MIT, no change to its source. The board files carry no license line of their own; `board/tx_initialize_low_level.S` is written after upstream's example. **Proof logs:** `logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt` (raw console text beside each as `.raw`). Full tables: `RESULTS.md`.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md). 1 kB = 1,024 bytes. A **tick** is the RTOS's regular timer interrupt (1,000 a second). **Priority inheritance** lifts a low thread that holds a mutex to the priority of a thread waiting for it. A lower ThreadX priority number is a higher priority. Checked 2026-12-14 on an Apple-silicon Mac with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07 and SysConfig 1.28.0 (`logs/tool-versions.txt`, read after the runs), one LP-MSPM0L1306, J16 and J17 on XDS.

## What was done

- **What existed.** ThreadX has a Cortex-M0 port upstream (`ports/cortex_m0/gnu`). It assembles unchanged with TI Arm Clang.
- **What is ours.** Three board files: `board/tx_initialize_low_level.S` (32 MHz SysTick at 1,000 Hz, exception priorities), `board/tx_user.h` (options) and `board/main.c` (the test). The SDK's start-up file supplies the vector table; ThreadX's `PendSV_Handler` and our `SysTick_Handler` override its weak names.

## Run it

```bash
python3 -m venv venv && venv/bin/pip install pyserial
cd ports/threadx-mspm0 && bash build.sh
python3 ../../tools/frl/frl.py backup --board mspm0l1306 --probe <probe serial>
python3 ../../tools/frl/frl.py flash --board mspm0l1306 --image out/test/threadx.out --probe <probe serial>
venv/bin/python3 host/threadx_test.py --port /dev/cu.usbmodem<probe serial>1 --log logs/try
```

1. The venv step runs once.
2. The build writes `out/test/threadx.out`; `out/test/size.txt` shows 23016 in the text column and 3102 in bss, as in `logs/size.txt`.
3. Backup and flash print their own result. A refusal starts with `FRL-E`; the [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md) explains each code.
4. The test takes about 6 minutes and ends `RESULT 17 of 17`. The line before it passes the clock window with a tick near 1,005 Hz.

`build.sh` builds from `../../third-party/threadx` and never touches a probe; `APP=min`, `TRIM=1` and `SYSTICK=1` select the other images. Upstream is in `third-party/threadx/` at the tag above. Kept: `common/`, `ports/cortex_r5/ac6/` (the AM243 port), `ports/cortex_m0/gnu/`. No file in it was changed.

## The test

Four threads: console (priority 2) and workers hi (4), mid (8) and lo (12). The host runs 200 priority-order rounds, 20 mutex rounds with and without inheritance (lo must read priority 4 with it, 12 without), 1,000 and 20,000 queue messages checked by number, and a stack check (every stack keeps 32 bytes unused).

## What was measured

| Check | Result |
|---|---|
| Checks | 17 of 17 in each of 3 runs |
| Tick against the Mac, 328 s, 109 points each | 1,005.42, 1,005.42 and 1,005.25 Hz (+0.542, +0.542 and +0.525 percent; residual 1.1 to 1.4 ms rms) |
| Priority order | 200 of 200 rounds in each run |
| Mutex | with inheritance 20 of 20, lo at priority 4, 20 inheritances; without, 20 of 20, lo at 12, 0 inheritances |
| Queue | 1,000 and 20,000 messages, sent = received, 0 sequence errors; the kernel counted 1,857 and 37,184 sends, because it also counts the sends that found the queue full |
| Stack use, largest first | console 388 of 512 bytes, mid 212 of 256, interrupt stack 204 of 256, lo 196 of 256, hi 148 of 256 |

The tick check fits a straight line through the board's 1 ms count against the Mac's clock. The board's clock reads 0.525 to 0.542 percent fast.

**Speed** (cycles at 32 MHz, 1,000 passes after 16 warm-up passes, best of three runs; the bests differ by 0 to 1 cycle). The counter is TIMG0, a 16-bit timer at the CPU clock, so a count is a cycle. Each value includes one timer read (3 cycles).

| Test | Best | Worst | Average |
|---|--:|--:|--:|
| Yield round trip, two equal-priority threads (2 switches) | 544 | 661 | 547.8 |
| `tx_semaphore_put` to the first line of the waiting higher-priority thread | 389 | 503 | 391.2 |
| Interrupt entry: pend I2C1 to the first line of its C handler | 44 | 137 to 155 | 44.1 to 44.2 |
| Interrupt to thread: pend to the first line of the thread woken in the handler | 477 | 589 | 479.1 to 479.2 |

"Worst" includes a tick landing inside the pass. Running the benchmarks again with SysTick as the clock gave bests of 543, 385, 44 and 477 cycles, within 4 cycles of the TIMG0 values. The semaphore ping-pong, the "no tick" column, and the comparison with FreeRTOS on this chip and ThreadX on the Cortex-R5F are in `RESULTS.md`. FreeRTOS switches faster here (199 to 250 cycles per switch); ThreadX wakes a higher-priority thread faster from a semaphore or an interrupt.

## Size

Upstream's defaults do not fit. They create a system timer thread with a 1,024-byte stack, and the test image then needs 4.2 kB of RAM, 254 bytes over the 4 kB the chip has (`logs/size.txt`, never flashed). `TX_TIMER_PROCESS_IN_ISR` removes the thread and gives the 3.0 kB that ran. The trimmed kernel is 3.3 kB of flash and 1.0 kB of RAM with one thread; every build is in `RESULTS.md`.

## If you see this

| What you see | Cause | Do this |
|---|---|---|
| The image needs 4.2 kB of RAM, more than the chip has | The system timer thread's 1,024-byte stack | Define `TX_TIMER_PROCESS_IN_ISR` (`board/tx_user.h`) |
| A priority-inheritance check reads the creation priority | `tx_thread_info_get` returns the priority a thread was created with | Read the thread block's `tx_thread_priority` field |
| Kernel queue counters exceed the messages sent | They count calls, including sends that found the queue full (1,857 after 1,000 messages) | Expect sent plus full and received plus empty |
| Commands sent to the console are lost | The UART's receive FIFO holds 4 bytes and the console polls once a tick | Send one byte at a time, 3 ms apart |

## Limits

- The test interrupt and the tick share a priority level. Preemption threshold is compiled out.
- Threads run in privileged mode; the port has no memory protection.
- One board, one Mac. The trimmed images and the two ladder builds were not run.
- Run 3's first try ended early without its clock fit; cause unknown. It was repeated, and the first try is kept as `logs/void-run3-interrupted.txt` and not counted.

## What this does not show

- Interrupt nesting, time slicing, software timers or memory pools.
- Other MSPM0 chips, or a compiler other than TI Arm Clang.

Next: add time slicing, timers and pools to `host/threadx_test.py`, or read `../threadx-am243/README.md` for the same kernel on the Cortex-R5F.
