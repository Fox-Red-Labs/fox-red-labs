# Eclipse ThreadX 6.5.2 on the LP-AM243 (AM2434): 26 checks and thread-switch cycles on a Cortex-R5F

Yes. Eclipse ThreadX 6.5.2, with no change to its source, runs on one Cortex-R5F core of the LP-AM243 under TI Arm Clang. Upstream's eight-thread sample runs, a host script passes 26 of 26 checks in each of 3 runs, and a thread-to-thread switch takes 202.5 cycles (0.253 us at 800 MHz). The image is 92.5 kB of load size and 356.5 kB of RAM; about 285 kB of that RAM is the test harness's arrays and thread stacks, not ThreadX. Interrupt latency and the comparison with FreeRTOS are under "What was measured".

**Upstream:** Eclipse ThreadX, tag `v6.5.2.202603b_rel`, commit `b2868c3d2849aab95d04cedcf8885d3f81798c86`, MIT, no change to its source. **Proof logs:** `ports/threadx-am243/logs/queue-proof-run1.txt`, `queue-proof-run2.txt`, `queue-proof-run3.txt`; FreeRTOS comparison: `freertos-task-switch-run1..3.txt`, `switch-*-run1..3.txt`.

Terms: [vocab](../../docs/vocab.md), [LP-AM243 FAQ](../../am243x/FAQ.md). 1 kB = 1,024 bytes. **VIM** is the chip's vectored interrupt manager and **ISR** an interrupt service routine. **PMU** is the core's cycle counter, **DMTimer** a general timer (TCRR is its count register, TLDR its load value) and **RTI** the real-time interrupt timer. **MPU** is the memory-protection unit. **VFP** is the floating-point unit and its registers. The **T bit** in the status register selects Thumb or ARM instructions. **`.bss`** is zero-initialised data. **Priority inheritance** lifts a low thread that holds a mutex to the priority of a thread waiting for it. A **time slice** is how long equal-priority threads run before the next one takes over. Checked 2026-12-05 on an Apple-silicon Mac, macOS 26.5, MCU+ SDK for AM243x 12.01.00.33 (no-RTOS libraries), TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0, CCStudio 21.0.1 (its DSLite loads the image), one LP-AM243 (R5FSS0-0 at 800 MHz).

## What the SDKs include

The AM243x SDK (12.01.00.33) includes FreeRTOS; no ThreadX was found in its `kernel` folder. The AM263Px SDK (26.01.00.08) includes ThreadX 6.1.1 (`TI_ARM_CLANG/ARM_CR5F` port, VIM interrupt controller, `kernel/threadx`). Nothing found in it targets the AM243x, so the work here is the Cortex-R5 low-level layer for this part, written against the AM263Px layer as a reference only.

## What is here

| Path | What |
|---|---|
| `build.sh` | Builds the image with TI Arm Clang (SysConfig output from the SDK's CoreMark example, ThreadX `common/`, the `cortex_r5/ac6` port, our board layer, upstream's sample). Build only, no probe |
| `board/frl_vectors.S` | Exception vectors, IRQ entry, kernel start, `_tx_initialize_low_level` |
| `board/main.c` | Board start-up, VIM dispatcher, 1 kHz tick from a timer, second timer for latency and for the queue sampler, test threads, serial commands |
| `board/tx_user.h` | 1,000 ticks per second, stack checking on |
| `host/threadx_host.py` | Loads the image (RAM), drives the console, prints PASS and FAIL lines and `RESULT n of m` |
| `build-freertos.sh`, `board-freertos/switch_bench.c`, `host/switch_compare.py` | The FreeRTOS comparison: the SDK's FreeRTOS kernel compiled from source with chosen flags, a benchmark timed like the ThreadX one, and the script that runs either image three times. Build only; no probe |
| `EXPECTATION-second-look.txt`, `EXPECTATION.txt` | What was expected before the measurements |
| `logs/` | `queue-proof-run1..3.txt` (the 26-check board runs of the current image), `switch-<rtos>-<flags>-run1..3.txt` (the switch comparison), `freertos-task-switch-run1..3.txt` (TI's prebuilt example), `size*.txt` |
| `RESULTS-ROWS.csv` | The measured rows |

Upstream is in `third-party/threadx/` at tag `v6.5.2.202603b_rel`, commit `b2868c3d2849aab95d04cedcf8885d3f81798c86` (MIT, `LICENSE.txt` kept). Kept: `common/`, `ports/cortex_r5/ac6/`. No file in it was changed.

## Run it

Needs: CCStudio 21.0.1, the MCU+ SDK for AM243x 12.01.00.33 under `~/ti` (or `FRL_AM243_SDK=<folder>`), TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0 and `pip install pyserial`; the install steps are in [`am243x/README.md`](../../am243x/README.md).

```bash
ports/threadx-am243/build.sh                        # out-threadx/threadx.out, .map, size.txt
python3 ports/threadx-am243/host/threadx_host.py run \
  ports/threadx-am243/out-threadx/threadx.out ports/threadx-am243/logs/run.txt
```

The image is loaded into RAM with `am243x/tools/ram_run.js`, which needs `FRL_PROBE=<probe serial>` or `FRL_CCXML=<your .ccxml>` set; `threadx_host.py` also reads `FRL_PORT=<port>` (or `--port`), and looks for CCStudio under `/Applications/ti` and `~/ti` (`FRL_CCS` or `FRL_TI_ROOT` name another place). No flash is written; a power cycle restores the board. The console is the probe's second serial port (`/dev/cu.usbmodem<probe serial>1`) at 115200 baud. `RESULT 26 of 26` closes a clean run (about 4 minutes). By hand: `STAT` prints every counter and the queue's front and last message, `STK` the stack use, `PI1`/`PI0`, `SLICE`, `CSW`, `CSW2`, `LAT`, `TMR`, `QS` then `QR` (the queue sampler).

The switch comparison: `build.sh` for ThreadX (`OPT=-Os` for a second level), `build-freertos.sh` for FreeRTOS (`OPT`, `ISA`, `LTO`, `LATENCY` variables, described in its header), then `python3 host/switch_compare.py threadx|freertos <image> <log>`.

## What was done

- **Port folder.** Upstream's Cortex-R5 port has one folder, `ac6` (GNU-syntax `.S`, for Arm compilers); it assembles unchanged with TI Arm Clang. Everything ThreadX or a thread runs must be built in ARM state (`-marm`): `tx_thread_stack_build` copies the T bit from the current CPSR, so a Thumb-built start would give threads a Thumb frame they cannot run. The SDK's generated files stay Thumb.
- **Vectors.** `frl_vectors.S` replaces the SDK's vector table. IRQ goes to ThreadX's `_tx_thread_context_save`, then a C dispatcher, then `_tx_thread_context_restore`. Reset and the other exceptions keep the SDK's handlers.
- **VIM.** The SDK enables the VIM's vector port, so the CPU takes the address from the VIM's per-interrupt vector registers instead of the IRQ vector. All 512 of those registers are rewritten to point at ThreadX's entry.
- **Dispatcher.** The SDK's `HwiP_irq_handler_c` turns IRQs back on around each callback (it supports nested interrupts). That is unsafe in IRQ mode under ThreadX and caused a prefetch abort. `frl_irq_dispatch_c` repeats its steps (read the active interrupt, call the registered callback, acknowledge) with no nesting.
- **Tick.** TIMER9 (an SDK DMTimer, 25 MHz) counts from its load value to overflow once every 25,000 counts: 1 kHz. The SDK's own TIMER8 tick keeps running at lowest priority and is unused.
- **System stack and kernel entry.** The IRQ-mode stack the SDK sets up is ThreadX's system stack (2,048 bytes (2.0 kB), set by the build). `frl_kernel_start` enters supervisor mode with interrupts off and jumps to `_tx_initialize_kernel_enter`; threads run in supervisor mode.
- **Sample.** Upstream's `sample_threadx.c` is compiled as is; `-Dmain=sample_main -Dtx_application_define=sample_application_define` hands start-up to `board/main.c`, which adds the test threads and the console.

## What was measured

All numbers are from `logs/queue-proof-run1..3.txt`, same image, a fresh RAM load for each run. The cycle counter is the ARM PMU (800 MHz). In short: interrupt to thread has a median of 1.69 us and a worst case of 4.4 to 5.1 us in three runs of 10,000 events each, and against FreeRTOS built from source with the same flags and timed the same way, ThreadX's semaphore switch is 5.5 times faster with TI's FreeRTOS configuration and 2.3 times faster with that configuration's latency option on (see "Against FreeRTOS").

| Check | Result |
|---|---|
| Start-up | Banner 0.21 s after the load returns |
| Tick against the Mac clock, 29 s | 999.979, 1000.068 and 999.996 Hz (limit 0.2 percent); the core clock agrees within 0.01 percent |
| Sample counters (threads 0, 3 to 7, event flags) | Match the expected ratios in every one of 30 samples a second apart |
| Queue between threads 1 and 2 | Exact invariant holds in 3,000,000 interrupt-time snapshots and in 90 console snapshots, 0 violations (below) |
| Priority inheritance | On: low thread boosted to priority 5, medium ran 0 counts before the high thread got the mutex (20 ticks). Control with it off: medium ran first (60 ticks) |
| Time slicing, 10 ticks | Slices of 9.9 and 10.0 ticks; the two threads' loop counts differ by less than 0.002 percent |
| Timer callback every 100 ticks | Mean period 100,002.5 us on all three runs (25 ppm long; the cycle counter and the 25 MHz timer use different oscillators; the cause was not isolated) |
| Stack high-water marks | 21 stacks, ThreadX's own checker and a fill scan agree to the byte; largest user is the console thread at 2,052 of 4,092 bytes (4.0 kB); the IRQ stack uses 160 of 2,048 |
| Context switch, two threads yielding | 202.5 cycles per switch (0.253 us), spread 202.1 to 203.7, 200,000 switches each run |
| Context switch, semaphore ping-pong | 360.1 cycles per switch (0.450 us), batches 358.3 to 367.7 |

**Interrupt to thread** (second timer's overflow interrupt releases a semaphore that wakes a high-priority thread; the timer's own counter gives the time the pend took to be served): 10,000 events per run.

| Part | Median | 99th percentile | Worst of 3 runs |
|---|---|---|---|
| Pend to ISR entry | 160 cycles (0.20 us) | 256 to 288 cycles | 992 cycles (1.24 us) |
| ISR to thread running | 1.194k cycles (1.49 us) | 1,404 to 1,409 | 3.937k cycles (4.92 us) |
| Total | 1.353k to 1.354k cycles (1.69 us) | 1,614 to 1,616 | 4.058k cycles (5.07 us) |

The to-ISR part is read from a 25 MHz timer, so its resolution is 40 ns (32 cycles).

**Size** (from the linker map of the build, error checking on, `-O2`):

| Part | Code | Read-only data | Data and bss |
|---|---|---|---|
| ThreadX kernel (`common/`) | 21,432 | 20 | 1,620 |
| Port assembly and vectors | 1,144 | 0 | 0 |
| Upstream sample | 1,656 | 139 | 1,796 |
| Board layer and test harness (`main.c`, with the queue sampler) | 20,082 (code and strings) | included | 291,884 |
| SDK drivers library | 54,356 | 5,954 | 936 |
| SDK no-RTOS library | 21,612 | 1,190 | 53,400 |
| C library, system calls, compiler runtime | 21,784 | 582 | 1,850 |

(Object sizes before the linker's dead-code removal, so the rows add up to more than the image.) The linked image has `.text` 87,616, `.rodata` 5,904, `.data` 1,152, `.bss` 314,704, `.sysmem` 32,768 and `.stack` 16,384 bytes (16.0 kB). Load size is 94,672; RAM is 365,008. About 285 kB of the RAM is the harness's arrays and thread stacks, not ThreadX; ThreadX's kernel data is 1.6 kB.

**The queue between threads 1 and 2.** The sample's two counters can differ by -1 to 101. That is expected, not a fault. In upstream's sample (`sample_threadx.c`) thread 1 and thread 2 both run at priority 16 with a 4-tick time slice and share a queue of 100 one-word messages. Thread 1 increments `thread_1_counter`, calls `tx_queue_send` (line 228) and only then increments `thread_1_messages_sent` (line 235); thread 2 calls `tx_queue_receive` (line 254) and then increments `thread_2_messages_received` (line 262). The two counters therefore lag the kernel's own sent and received counts, S and R, by e1 and e2, each 0 or 1: `m1 - m2 = (S - R) - e1 + e2` with `S - R` the queue's fill, 0 to 100, so the difference lies between -1 and 101. The console thread (priority 15, higher than both) prints the counters from inside `TX_DISABLE`, so one `STAT` line is one atomic snapshot.

Each message holds the value `thread_1_messages_sent` had when it was enqueued, so in a non-empty queue the front message is R and the last message plus one is S. That gives e1 and e2 exactly, and the check is: e1 and e2 are each 0 or 1, and last + 1 - front equals the queue's enqueued count; for an empty queue (S = R) the difference must be -1, 0 or 1. The host script checks this on every `STAT` line, and the board checks it 1,000,000 times per run from a 20.1 kHz timer interrupt (`QS`, `QR`; interrupts are off in the handler and ThreadX keeps them off while it changes a queue, and the period is not a multiple of the 1 ms tick, so the snapshots land at random instructions). Result, three runs, 3,000,000 snapshots: 0 violations of the exact check; sent minus received went from -1 to 101 and never outside; -1 occurred in 1.8 to 1.9 percent of snapshots (18,632, 18,175, 18,361 per run) and 101 in 1.8 percent (17,974, 17,879, 18,146); the fill was 0 in 3.5 percent and 100 in 3.6 percent. In a non-empty queue, e1 was 1 in 77 percent and e2 in 78 percent of snapshots. The offsets last that long because a thread woken by the other (the sender freed by a receive, the receiver handed a message on an empty queue) has the same priority and does not run until the other blocks, so its increment waits through a whole fill or drain of the queue. So -1 to 101 is the exact reachable range, not a loose one, and nothing in 3,000,000 snapshots points to a fault.

**Against FreeRTOS on the same core.** Same board, same SDK, same 1 kHz tick, same cached OCSRAM region for code and data (the generated MPU tables give both builds the same attributes for it), and the same timing: the PMU cycle counter around batches of 1,000 round trips (two task switches each), 100 batches, two tasks passing a semaphore, the higher-priority one answering. The FreeRTOS kernel V11.1.0 is compiled from the SDK's source by `build-freertos.sh` with the flags in the first column; its drivers library is the SDK's prebuilt FreeRTOS variant. Each row is three fresh loads; each figure is the median over the 200 batches of the last run (the range of batches in brackets), and the three runs agree within 1.5 cycles.

| Build | Cycles per switch | ns per switch | Ratio to ThreadX |
|---|---|---|---|
| ThreadX 6.5.2, -O2, ARM | 360.1 (358.3 to 367.7) | 450 | 1 |
| FreeRTOS, -O2, ARM, TI's configuration | 1,968.0 (1,967.1 to 1,968.9) | 2,460 | 5.5 |
| FreeRTOS, -O2, ARM, latency option on | 824.9 (823.1 to 829.8) | 1,031 | 2.3 |
| ThreadX, -Os, ARM | 347.8 (346.0 to 348.7) | 435 | 1 |
| FreeRTOS, -Os, ARM, TI's configuration | 2,008.5 (2,008.1 to 2,010.4) | 2,511 | 5.8 |
| FreeRTOS, -Oz -flto, Thumb (the flags of TI's kernel library), TI's configuration | 1,883.5 (1,882.2 to 1,884.3) | 2,354 | not buildable for ThreadX |

Direct-to-task notification, FreeRTOS only: 1,512.4 cycles (1,891 ns) at -O2 with TI's configuration, 600.5 cycles (751 ns) with the latency option. TI's prebuilt example, loaded unchanged (`freertos-task-switch-run1..3.txt`: example `-Os`, kernel library `-Oz -flto`, Thumb, `ClockP_getTimeUsec` timing): 2,439 ns per switch with semaphores, 1,963 ns with notifications, 2,695 ns for task, interrupt, task.

What changes the gap: the optimisation level and instruction set matter little (FreeRTOS 1.884k to 2.009k cycles over -Oz Thumb LTO, -O2 ARM and -Os ARM; ThreadX 347.8 to 360.1 over -Os and -O2), and the timing method does not matter: the same FreeRTOS loop read 2,460.1 ns by `ClockP_getTimeUsec` over the whole run and 2,460.1 to 2,460.3 ns by the PMU (the SDK clock has 1 us resolution over a 492 ms loop, 0.0002 percent; the PMU counts every core cycle, 1.25 ns, over batches of 2,000 switches). The gap is the kernel and its configuration. TI's `FreeRTOSConfig.h` enables the stack-overflow check, run-time statistics (every task switch calls `ClockP_getTimeUsec`) and the stats formatting functions, and the trace facility; the shipped header turns the first three off with `configOPTIMIZE_FOR_LATENCY 1`, and that alone takes 1.143k cycles (58 percent) off each switch. Which of those three costs most was not isolated. The remaining 465 cycles over ThreadX are FreeRTOS's design on this port: a queue-based semaphore, a software interrupt (`SWI 0`) for each yield and a general task-selection path (`configUSE_PORT_OPTIMISED_TASK_SELECTION` is 0), against ThreadX's direct scheduler; not analysed further. Both kernels run with 1 kHz ticks and the SDK's second timer tick, with interrupts and the cache set up by the same SDK code. Not identical: ThreadX is built against the SDK's no-RTOS libraries and FreeRTOS against its FreeRTOS libraries (the drivers and board libraries are prebuilt in both); ThreadX cannot be built Thumb (see "What was done"), so the Thumb row has no ThreadX partner; FreeRTOS saves no floating-point context here because its tasks do not use the FPU, the same as ThreadX with VFP support off.

Image sizes (`.text`, `.rodata`, `.data`, from `logs/size*.txt`): ThreadX image 94,672 bytes (92.5 kB) at -O2 and 81,856 at -Os, with a 19.6 kB harness; the FreeRTOS benchmark image (SDK libraries compiled from source, a 150-line application) 85,632 at -O2 ARM, 65,832 at -Os ARM, 76,472 with the latency option, 50,736 at -Oz Thumb LTO; TI's prebuilt example 58,160. The images carry different libraries, so these are not kernel-only sizes.

## Limits

- No interrupt nesting: a higher-priority VIM interrupt waits for the running handler.
- No FPU context save: the build leaves `TX_ENABLE_VFP_SUPPORT` off, so threads must not use floating point. The port can save VFP state; it was not enabled or tested here.
- Built in ARM state, not Thumb, because of the stack-build behaviour above.
- Error checking is on (the default); with `NOCHECK=1` the kernel would be smaller and faster. That was not built or measured.
- Tick 1 kHz; the SDK's TIMER8 tick still runs and takes an interrupt every millisecond, which is part of the worst-case figures.
- One core, RAM image, caches on. Flash boot was not tried.
- Latency is measured with one interrupt source and a quiet system, not under the sample's full load; the worst case is the worst of 10,000 events, not a proven bound.
- The queue's sent-minus-received difference of the sample's counters reaches -1 and 101 by design (see "The queue between threads 1 and 2"); the host script checks the exact relation, not only the range.
- The switch comparison is one pattern (two tasks, semaphore or notification) on one board; the FreeRTOS configuration effect was measured as one switch (all three options together), and the interrupt paths were not compared.

## The line

What existed: ThreadX for the AM263Px from TI (6.1.1), none for the AM243x, and upstream's generic Cortex-R5 port for ARM compilers. What was done: a vector and IRQ layer for the SDK's VIM, a non-nesting dispatcher, a timer tick, `_tx_initialize_low_level` and kernel entry (70 lines of assembly; the C board layer including the test harness is 517 lines), and a host script that checks the kernel's behaviour on the board. Verdict: runs. Upstream's sample and every check pass in three of three runs.

Would upstream take it as a pull request: the vector and dispatcher layer is specific to TI's MCU+ SDK and belongs in a board support example, not in `ports/cortex_r5`; the ARM-state build note could be added to the `ac6` port's readme.

## If it does not work

**`set FRL_PROBE=<probe serial> or FRL_CCXML=<connection file>`, `set FRL_PORT or pass --port`, `CCStudio scripting/run.sh not found`.** Cause: the loader, console port or CCStudio folder is not named. Fix: set `FRL_PROBE` (or `FRL_CCXML`), `FRL_PORT` (or pass `--port`) and, if CCStudio is not under `/Applications/ti` or `~/ti`, `FRL_CCS`. There is no default probe or port. `load failed:` or an empty console: see the [LP-AM243 FAQ](../../am243x/FAQ.md).

**`MCU+ SDK for AM243x 12.01.00.33 not found: install it under ~/ti or set FRL_AM243_SDK`.** Cause: the build cannot find the SDK. Fix: install it as in `am243x/README.md` or set `FRL_AM243_SDK`. The build looks only under `~/ti`.

**The sample's counters differ by -1 or 101.** Cause: the sample increments its counters after the queue calls, so they lag the kernel's counts by up to one; this is by design. Fix: none; see "The queue between threads 1 and 2". It is how upstream's sample counts.

| Symptom | Cause | Fix | Tag |
|---|---|---|---|
| Link: `tx_kernel_enter` undefined | The `ac6` port exposes `_tx_initialize_kernel_enter` | Call that | **Tool or docs** |
| Hang at the first interrupt | VIM vector port reads the handler address from `VIM_INT_VEC` registers, which pointed at the SDK's handler | Write all 512 registers to ThreadX's IRQ entry | **Our mistake** |
| Prefetch abort inside the dispatcher | SDK dispatcher enables IRQs around callbacks | Own non-nesting dispatcher | **Third-party behavior** |
| Tick count wrong by a large factor | Read the RTI instead of the DMTimer (TCRR counts up from TLDR to overflow) | Use the DMTimer registers | **Our mistake** |

## Where these facts come from

Numbers: `ports/threadx-am243/RESULTS-ROWS.csv`; logs in `ports/threadx-am243/logs/`; the three rows for TI's prebuilt FreeRTOS example are in `data/results/am243x.csv`, the ThreadX and FreeRTOS-benchmark rows only in the port's `RESULTS-ROWS.csv` so far.
