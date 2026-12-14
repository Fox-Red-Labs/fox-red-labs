# RT-Thread on the LAUNCHXL-F2800137: runs

**Yes, it runs.** RT-Thread 5.3.0 (kernel and the msh shell) runs on the LAUNCHXL-F2800137 at 120 MHz and answers commands on the probe's serial port at 115200 baud. The image is 56.1 kB of flash and 15.8 kB of static RAM. A host script types 25 checks into the shell; all 25 pass in each of 6 runs (runs 1 to 4 on an earlier build of the yield benchmark, runs 5 and 6 on the published image). One switch from a thread that yields to an equal-priority peer costs 1.12k CPU cycles (9.3 us, `logs/yield-bench-default.txt`); a yield with no peer to switch to costs 626 cycles (5.2 us); a semaphore hand-over between two threads costs 2.31k to 2.33k cycles (19 us). Where the cycles go: CYCLES.md. Measured 2026-12-04 and 2026-12-05. Check logs (25 checks each): `logs/rtt-check-run1.txt`, `logs/rtt-check-run2.txt`, `logs/rtt-check-run3.txt`, `logs/rtt-check-run4-final-image.txt`, `logs/rtt-check-run5-after-switch-work.txt`, `logs/rtt-check-run6-after-st0-work.txt`. Rebuild: `ports/rt-thread-c2000/build.sh` (needs C2000Ware and the C2000 compiler; `tools/frl/toolpath.py` finds them).

Contents: [What broke](#the-line), [What is here](#what-is-here), [Ten-minute path](#ten-minute-path), [Results](#results), [Where the cycles go](#where-the-cycles-go), [Sizes and heap](#sizes-given-to-threads-and-the-heap), [Changes to upstream](#changes-to-upstream-3-files-14-lines-added-10-removed-plus-the-trace-only-lines-in-a-fourth), [Questions](#questions), [Limits](#not-done-and-limits).

Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md). 1 kB = 1,024 bytes; a C28x word is 16 bits (2 bytes). Checked 2026-12-04 and 2026-12-05 with CCStudio 21.0.1, C2000 compiler 25.11.1.LTS, C2000Ware 26.02.00.00 LTS, UniFlash 9.6.0 and probe firmware 3.0.0.43; the host script is Python 3 with pyserial.

Upstream RT-Thread has a C28x CPU port (`libcpu/ti-dsp/c28x`) and one board package, for the TMS320F28379D; no package for any F280013x part was found in a search of the repository. This port reuses the CPU port, replaces the board package (clock, SCI, tick timer, linker file, configuration) and fixes four things that stopped it on this chip and compiler.

| Item | Value |
|---|---|
| Upstream | RT-Thread v5.3.0, commit `99428a1e7f7447955aa860f7c969273a12095b8f`, Apache-2.0 (`third-party/rt-thread/LICENSE`) |
| Compiler | cl2000 25.11.1.LTS, `-v28 -ml -mt --float_support=fpu32 --abi=eabi -O2`, C2000Ware 26.02.00.00 |
| Flash | 28.7k words = 56.1 kB (21.9 percent of 256 kB): `.text` 18k words, `.const` 10,353, `.cinit` 154, shell table 96 |
| RAM | 8.08k words = 15.8 kB (44 percent of 36 kB): `.bss` 7.13k words, `.data` 349, boot stack 512 |
| Tick | 1 kHz, CPU timer 2; SYSCLK 120 MHz from the 20 MHz crystal (the build default) |
| Console | SCI-A on GPIO28 (RX) and GPIO29 (TX), 115200 8N1, the probe's first serial port |
| Written to flash | main flash only, 256 kB image through `c2kflashback.js`, about 60 s, `verifyBinaryProgram: ok` |

## The line

What existed: RT-Thread's own C28x kernel port and one board package for the F28379D (two CPUs, 204 kB of RAM, other peripherals). No RTOS for this chip was found in C2000Ware 26.02.00.00.

What was done: copied only the folders the kernel and shell need (`src`, `include`, the C28x CPU port, `components/finsh`, `device.c`), wrote a new board layer and linker file for the F2800137, wrote a configuration that fits 36 kB of RAM, added demo commands, and built with a short script instead of RT-Thread's SCons tooling.

What broke, with cost and fix (the last two cost most of the time):

1. `fatal error: cannot open source file "sys/errno.h"` (`include/rttypes.h` line 21; `sys/types.h` is missing too), then `error: identifier "ENODATA" is undefined` (`src/klibc/kerrno.c` line 48). cl2000 has neither header. Fix: two shim headers in `board/sys/`. Minutes.
2. `error: struct "rt_thread" has no field "remaining_tick"` (`components/finsh/cmd.c` line 310). The branch for stacks that grow upward, the one the C28x takes, uses a field name that moved into `RT_SCHED_PRIV(thread)`. Fix: the same name the other branch uses. Minutes.
3. A clean build printed the banner and then nothing. The chip had fallen into the boot ROM. A debugger run to the first thread showed the first thread's stack pointer jump from 0x80AA to 0x170 inside a library prolog (`_prolog_c28x_2`, which ends in `MOV SP,P` with the product shift mode applied). RT-Thread builds a new thread's first interrupt frame with ST0 = 0, which means "shift left 1", so the stack pointer was doubled. The compiler's own start-up code runs `SPM 0` ("no shift"). Fix: ST0 = 0x0080 in `rt_hw_stack_init`. About two hours. Whether upstream's F28379D package hits this was not run; the ST0 test below shows the change is needed on this chip with upstream's file as it is.
4. The shell started its init functions from the wrong place. RT-Thread finds them by walking from one marker symbol to the next, so its `.rti_fn.*` sections must sit back to back in order. As separate output sections in the link file, TI's linker put `.rti_fn.0` to `.rti_fn.1.end` in one place and `.rti_fn.6` 10k words later, so the walk called garbage. Fix: one `GROUP` with the sections in order (`board/f2800137_rtt.cmd`). About an hour.
5. `version` printed `0.5.0` for 5.3.0, and `list thread` columns were shifted. The shell prints 32-bit values with `%d` and `%08x`; on the C28x an `int` is 16 bits, so each 32-bit argument shifts every argument after it. Fix: `%lx` or an `int` cast. Minutes.

Verdict: runs. The kernel port needed one changed line to run on this chip; everything else is board layer, link file and print formats.

## What is here

| Path | What |
|---|---|
| `build.sh` | Build only (never touches a probe): compile the kernel, shell, board layer and demo, link, write `rtt.out` and `rtt.map`. `CLOCK=intosc` selects the internal oscillator; `EXTRA=` adds compiler flags |
| `mkraw.sh` | Turn `rtt.out` into the 256 kB raw flash image the flash script writes |
| `board/rtconfig.h` | RT-Thread configuration for this chip (sizes in 16-bit words, listed below) |
| `board/rtconfig_project.h` | Upstream's C28x project header; zero-latency mode is off unless `FRL_ZERO_LATENCY` is defined |
| `board/hw.c`, `hw.h` | Hardware layer over driverlib: clock, SCI-A with a receive interrupt and a 64-word queue, CPU timer 2 tick, CPU timer 1 as a free-running cycle counter, the interrupt vectors |
| `board/board.c` | Console device `scia`, heap, the `_args_main` entry that starts RT-Thread |
| `board/app.c` | Demo commands and the two demo threads; with `--define=FRL_TRACE=1` the `switch_trace` command |
| `board/f2800137_rtt_ramsw.cmd` | Link file variant that runs the switch path from RAM (build with `LCMD=` this file and `EXTRA=--define=FRL_RAMSW=1`); the shipped image does not use it |
| `board/f2800137_rtt.cmd` | Link file: code and constants in flash, data in RAMLS0 and RAMLS1 joined, boot stack in RAMM1 |
| `board/sys/` | The two missing headers |
| `host/rtt_check.py` | The proof: types commands on the console and checks the answers |
| `host/reset.js` | System Reset through the probe, then run (the chip does not start the new image until it is reset after a write) |
| `host/switch_trace.py`, `host/bench_cmd.py` | Run `switch_trace` and turn its stamps into per-stage cycle counts; send plain commands such as `yield_bench` and print the answers |
| `host/break_at.js` | Debug aid: run to an address, print registers and memory; how the stack-pointer jump (What broke, item 3) was found |
| `st0test/`, `host/st0_run.py`, `host/st0_all.sh` | The ST0 test (next section): a test image that replaces the main thread and shell with a soak of assembly threads; `build.sh` with `ST0TEST=1` and `CPUPORT=upstream`, `port` or `sxm` builds it |
| `logs/` | Linker map, flash log, six run logs, the ST0 test logs in `logs/st0/`, the switch traces and yield runs, and two variant runs in `logs/variants/` |
| `RESULTS-ROWS.csv`, `EXPECTATION.txt` | Rows for the results store, the port entry, and the expectation written before the first measurement |

Upstream source is in `third-party/rt-thread/` (2.4 MB on disk: the kernel, the C28x CPU port, the shell, `device.c` and the upstream F28379D package in `bsp-ref/` for reference only; `PINNED-COMMIT.txt` lists what was kept).

## Ten-minute path

Set `CCS` to your CCStudio `ccs` folder first (for example `export CCS=<your CCStudio ccs folder>`); the host scripts also find it through `FRL_CCS` or `FRL_TI_ROOT`.

Back the flash up first (`python3 tools/frl/frl.py backup --board f2800137 --probe <serial>`). Never write the boot configuration; this image does not.

```bash
ports/rt-thread-c2000/build.sh                       # 15 s, writes ./out-rtt/rtt.out and rtt.map
ports/rt-thread-c2000/mkraw.sh out-rtt                # writes out-rtt/rtt-raw.bin
"$CCS"/scripting/run.sh c2000-launchpad/tools/c2kflashback.js out-rtt/rtt-raw.bin out-rtt/readback.bin
FRL_PROBE=<probe serial> "$CCS"/scripting/run.sh ports/rt-thread-c2000/host/reset.js
```

Open the probe's first serial port (`<port>`) at 115200:

```text
 \ | /
- RT -     Thread Operating System
 / | \     5.3.0 build Dec  5 2026 00:16:03
 2006 - 2024 Copyright by RT-Thread team
msh >list thread
thread   pri  status      sp     stack size max used left tick   error  tcb addr   usage
-------- ---  ------- ---------- ----------  ------  ---------- ------- ------ ---
demoB      3  suspend 0x00000061 0x00000180    24%   0x00000005 EINTRPT 0x9556  N/A
...
msh >sem_demo 1000
sem_demo: passes=1000 of 1000 cycles=2325979 cycles_per_pass=2325 PASS
```

In RT-Thread 5.3.0 the listing commands are `list thread`, `list sem`, `list mutex` and `list timer`; there is no `list_thread`.

Demo commands: `sem_demo [n]` (two threads pass a semaphore n times), `mutex_demo` (priority inheritance), `yield_bench [n] [1]` (two threads yield and the answer is cycles per switch; with a third argument one thread yields alone, so nothing switches), `tmr_start ms` and `tmr_stop` (a periodic timer counts its expiries), `tick_now` (kernel tick and CPU cycle counter), `rtt_info` (clock, heap, boot time).

The host proof (Mac, Python 3 with pyserial; it holds the port open for the whole run):

```bash
python3 ports/rt-thread-c2000/host/rtt_check.py <port> --reset --window 60
```

## Results

Six check runs, every run 25 of 25. Runs 1 to 4 used an earlier build of the yield benchmark, which did not make both threads ready before either ran; their `yield_cycles_per_switch` of 639 is close to the 626 cycles of a yield with no peer, so those yields mostly did not switch. Run 5 (`run5-after-switch-work`) is the published image and reads 1,117, the same as the three runs in `logs/yield-bench-default.txt`. Run 6 (`run6-after-st0-work`, built 2026-12-07 after the ST0 test) also reads 1,117.

| Measurement | Value | Method and limits |
|---|---|---|
| Host checks | 25 of 25, runs 1 to 5 | `version` shows 5.3.0; `list thread` shows `tidle0`, `tshell`, `demoA`, `demoB` with stack use under 80 percent; `list sem` shows the demo semaphores; `list mutex`; `list timer`; `sem_demo 1000` ends at 1000 passes; `mutex_demo` shows demoA at priority 3 while demoB waits and back to 6 after, and the order A, B, medium; a 100 ms timer; heap used equals its start level after all demos; a wrong command is answered and the shell lives |
| Thread switch (yield to a peer) | 1.12k cycles = 9.31 us | Two equal-priority threads, both made ready before either runs, 2000 yields each, 4000 switches, CPU timer 1 over the whole loop (includes the loop and two counter increments). 1,117 in each of 3 runs; 1,094 with upstream's zero-latency interrupt masking (3 runs); 995 with the switch path linked to run from RAM (3 runs). Code runs from flash at 2 wait states |
| Yield with no peer (no switch) | 626 cycles = 5.22 us | One thread yields 2000 times and no other thread is ready. 626 in each of 3 runs; 612 with zero-latency masking; 529 from RAM. |
| Semaphore hand-over | 2.31k to 2.33k cycles = 19.2 to 19.4 us | demoA (priority 6) and demoB (priority 3) pass one semaphore 1000 times; one pass is a release, a take and a switch. One way, not a round trip |
| Software timer | 101 expiries in a 10.11 to 10.21 s host window; mean period 100.00 ticks (first to last callback) in all 5 runs | `tmr_start 100`, host waits 10 s by the Mac's clock, then `tmr_stop`. The window runs from one prompt to the next, so it includes about 100 ms of command latency |
| Tick against the Mac clock | -25 to +349 ppm over 60 s (51, 146, -25, 248 and 349 ppm) with the crystal; +1,072 ppm on the internal oscillator (1 run) | `tick_now` before and after a 60 s sleep; kernel ticks (1 ms each) against the Mac's monotonic clock. The five readings spread over 374 ppm (22 ms in 60 s). A crystal does not move that much between runs, so the spread is the Mac's serial timing and this method cannot resolve the crystal's own error; the +1,072 on the internal oscillator is outside the spread. The CPU cycle counter gave the same figure within 15 ppm |
| Start-up | 1.25M cycles = 10.4 ms from the cycle counter's start (after the PLL is locked) to `main()` | Read by `rtt_info`. The time from reset through the boot ROM, the C runtime and `Device_init` is not included; the reset script takes 4.7 to 18.6 s because of the debug connection, so the prompt time from the Mac is not a start-up figure |
| Heap | 5.07k words usable, 2,392 at most in use | `rtt_info` after the demos; `yield_bench` creates and ends two threads and the heap returns to its start level |

The same measurement in this repo for another chip and kernel: FreeRTOS on the LP-AM13E230 takes 1.49 us per task switch (`data/results/am13e230.csv`, `rtos_task_switch`, different chip, kernel and method). RT-Thread's own documentation was not searched for a published figure.

The software frame is 38 words and the hardware frame 14; the switch cost comes from the scheduler's C code, not the register save (CYCLES.md).

## Where the cycles go

A switch from flash costs 1.12k cycles. Of the 1.10k cycles the stage trace accounts for, 845 are the scheduler's C code (`rt_thread_yield` and the decision to switch, with the interrupt mask taken and released eleven times), 98 are the return out of the scheduler and the switch interrupt, 51 the assembly save, 30 the restore, 43 the return into the incoming thread, 19 the switch request and 15 the benchmark loop. The assembly part is 22 percent of the total. Linking the scheduler and switch code to run from RAM saves 11 percent; upstream's zero-latency masking saves 2 percent. The method, the stage table, the variants and their logs are in CYCLES.md.

## Sizes given to threads and the heap

Everything below counts 16-bit words, the C28x's bytes.

| What | Words | Why |
|---|---|---|
| Heap (`rtt_heap`) | 5,120 (5,072 usable) | 2.39k words used at most; room for the shell's allocations and temporary threads |
| Idle thread | 384 | uses 27 to 45 percent |
| Shell thread `tshell` | 1,280 | uses 20 to 26 percent; `printf` formatting is the deepest call |
| Demo threads `demoA`, `demoB` | 384 each | 23 to 32 percent after the demos |
| Main thread | 512 | runs `main()` once, then ends and its stack returns to the heap |
| Boot stack (RAMM1) | 512 | used until the scheduler starts |
| Receive queue | 64 | SCI-A, filled by the receive interrupt |
| Console line buffer | 128 | `rt_kprintf` silently cuts a longer line at this size |

A thread's stack must also hold the frames of any interrupt that lands on it: the tick interrupt and the context-switch interrupt push 14 words in hardware and the compiler adds its own. RAM left: 8.81k words in RAMLS0 and RAMLS1, 504 in RAMM1, 728 in RAMM0.

## Changes to upstream (3 files, 14 lines added, 10 removed, plus the trace-only lines in a fourth)

| File | Change |
|---|---|
| `libcpu/ti-dsp/c28x/context.s` | About 90 lines of timestamp code, assembled only when `FRL_TRACE` is defined; nothing changes in the shipped image (its map differs from a build without the lines only in the link time stamp) |
| `libcpu/ti-dsp/c28x/cpuport.c` | A new thread's first frame sets `t_st0` to 0x00000080 (PM = no shift), 3 lines with a comment. The ST0 test shows the change is needed, and that 0x00000081 (PM no shift and SXM = 1, as at start-up) also passes |
| `components/finsh/cmd.c` | `remaining_tick` becomes `RT_SCHED_PRIV(thread).remaining_tick`; the thread, timer and tick lines use `%lx` or `%02d` with `unsigned long` or `int` casts (10 lines) |
| `src/kservice.c` | The version line casts its three numbers to `int` (1 line) |
| `src/utest`, `src/klibc/utest` | Not copied |

Not changed, and seen as warnings: `shift count is too large` in `__rt_fls` (`kservice.c` line 1392, `val <<= 16` on a 16-bit `int`; the scheduler does not call it), `enumerated type mixed with another type` in `object.c`, and `rt_exception_hook` set but never used.

Compiler flags the kernel needs that RT-Thread's SCons build sets for it: `--define=__RT_KERNEL_SOURCE__ --define=__RT_IPC_SOURCE__` (without them the scheduler functions are implicitly declared and 40 warnings appear).

## ST0 test: the cpuport.c change

Short answer: the change is needed, and 0x0080 is only part of the fix. The pinned upstream file, with the port's lines removed, starts every new thread with ST0 = 0, which is PM = shift left 1 and SXM = 0; the C start-up code leaves ST0 = 0x0099 (PM no shift, SXM = 1). The port's 0x0080 fixes PM and leaves SXM = 0. 0x0081 sets both PM and SXM as start-up does and passed everything below. The shipped image uses 0x0080 (25 of 25 checks pass with it, `logs/rtt-check-run6-after-st0-work.txt`); an image with 0x00000081 has not been run through the 25 checks.

Method (`st0test/`, `host/st0_run.py`; 2026-12-07, 3 runs of each image, 65 s each, logs in `logs/st0/`, rows in `RESULTS-ROWS-st0-2026-12-07.csv`). The images differ only in `cpuport.c`. Each thread starts in assembly that records ST0 and three results that depend on its mode bits (3000*7 read with the thread's PM, a 0xFFFF load that sign-extends only with SXM = 1, a saturating add that needs OVM = 1) before any compiled code runs. Three worker threads then run assembly loops with different OVM, SXM, PM and TC (2000 checks per call, 17,000 calls each per 65 s run) under a 1 kHz tick with a time slice of 1 and a 10 kHz timer interrupt that changes all four mode bits before IRET. A spawner starts a short thread about every 2 ticks (2 ms).

| Image | Result in 3 of 3 runs |
|---|---|
| upstream ST0 = 0 | Entry ST0 0x0000, product 42000 (expected 21000), SXM load 0x0000FFFF in all 6 short threads; the console stops 0.05 to 0.06 s after the banner. A thread with a plain C entry (second image) prints nothing |
| port ST0 = 0x0080 | Product right (21000) in every one of 5,398 to 5,477 short threads, but SXM = 0 at entry in every one; soak: 0 errors, 0 mode leaks. The plain C thread prints and widens int -1 to 0xFFFFFFFF correctly |
| ST0 = 0x0081 | 0 of 5,777 short threads wrong; soak 0 errors, 0 leaks |

What this resolves: mode bits are kept per thread across switches and interrupts (hardware saves ST0; 0 errors in about 34 million checks per thread, with both 0x0080 and 0x0081), so the only defect is the first frame. What it does not: which thread's first compiled instruction stops the upstream image (inferred; no debugger capture was kept), whether upstream's F28379D package is affected (not run), the carry flag and the overflow counters (not compared), and any C code that depends on SXM = 1 (the one case tried, an `int` of -1 widened to `long`, gave 0xFFFFFFFF with SXM = 0).

## Where a C28x byte mattered

1. **Sizes are words.** `sizeof` counts 16-bit words, so a stack of 384 is 768 B, the heap array of 5,120 is 10 kB, and `RT_ALIGN_SIZE 4` is 8 B. `rt_uint8_t` and `char` are 16 bits (`board/rtconfig_project.h` defines `int8_t` and `uint8_t` because `stdint.h` omits them).
2. **Strings cost double.** One character per word: `.const` is 10.3k words (20.2 kB), with about 20 kB of strings in the flash image (assert messages with function names, help lines, error names).
3. **The first thread frame.** The frame is 52 words of 32-bit fields; the CPU ignores bit 0 of a 32-bit address, so upstream sets the start address one word off (`stk += 1`) and the saved fields land on even addresses. Changing that offset breaks the frame. ST0's product shift mode is part of this frame (What broke, item 3).
4. **Print formats.** `int` is 16 bits and `long` 32: `%x`, `%d` and `%u` take 16 bits, `%lx`, `%ld` and `%lu` take 32. A 32-bit value under `%d` prints a wrong number and shifts every later argument (What broke, item 5). `RT_USING_LIBC` is defined so the shell's `size_t` and `ssize_t` match.
5. **`__rt_ffs(int)`.** The C28x port's priority bit search takes a 16-bit `int`; this build uses 8 priorities. A configuration with 32 priorities would truncate it.
6. **The serial port.** SCI-A moves 8 bits in a 16-bit register; the receive interrupt masks with 0xFF and a character above 0xFF cannot be sent.
7. **Long loads and stores on a stack.** A 32-bit access to an odd address goes to the even address below it, silently. Code that lays 16-bit and 32-bit variables over the same words on an odd stack pointer corrupts them.

## Questions

### The banner prints and then nothing, or the chip sits in the boot ROM. What is wrong?

The first thread started with ST0 = 0, which doubles the stack pointer inside a library prolog. Set `t_st0` to 0x00000080 in `rt_hw_stack_init` (`libcpu/ti-dsp/c28x/cpuport.c`; this port already has it). The upstream file with the change removed prints the banner and stops: `logs/st0/st0-upstream-run1.txt`. The same image with 0x0080 runs: `logs/rtt-check-run6-after-st0-work.txt`.

### `version` prints 0.5.0 and the `list thread` columns are shifted. Why?

The shell prints 32-bit values with `%d` and `%08x`, and a C28x `int` is 16 bits, so each 32-bit argument shifts every argument after it. Use `%lx` or cast to `int`, as the changes table below lists. The unfixed output is in `logs/printf-orig-run1.txt`; the fixed output prints `5.3.0` (`logs/rtt-check-run6-after-st0-work.txt`).

### `list_thread` is not found. Which command lists threads?

Type `list thread` with a space. In RT-Thread 5.3.0 the commands are `list thread`, `list sem`, `list mutex` and `list timer`, and every one is checked in the 25 checks of each run log.

### I wrote the flash and the old image (or nothing) still runs. What now?

Run `host/reset.js` after the write; the chip does not start a new image until it is reset. The reset script took 3.9 to 18.6 s in the run logs (`reset_script_s` in the `NUMBERS` line), so wait for it before opening the port. A good write ends with `verifyBinaryProgram: ok` in `logs/flash.log`.

### `yield_bench` shows about 640 cycles, not 1,117. Is that a switch?

No. 639 is close to the 626 cycles of a yield with no peer, so most of those yields did not switch. Runs 1 to 4 used an earlier benchmark that did not make both threads ready before either ran; rebuild from the current `board/app.c`. Compare `logs/rtt-check-run1.txt` (639) with `logs/rtt-check-run5-after-switch-work.txt` (1,117).

### How long does each step take, and what was not run?

The build takes about 15 s, the flash write about 60 s (36.2 s of that is programming, `logs/flash.log`), and the host proof holds the port open for a 60 s tick window. Not run: an image with ST0 = 0x00000081 through the 25 checks, upstream's F28379D package, and any driver beyond the console (LED1, file system, network). The limits section lists the rest.

## Not done, and limits

- Only the F2800137 was run. The build uses a script (`build.sh`), not RT-Thread's SCons and Env tooling, so the board package is not in upstream's shape.
- Only the kernel, shell, one console device and the demo commands are built: no file system, no serial framework, no network, no pin or PWM drivers. LED1 (GPIO20) has a function in `hw.c` that nothing calls and nothing checked.
- The tick figure is limited by the Mac's serial timing (five readings spread over 374 ppm); the internal-oscillator figure is one run.
- The interrupt-masking mode of upstream's package (zero latency) also runs here, 25 of 25 in 1 run; it saves 23 cycles per switch and 14 per yield (3 runs each). The shipped image uses the plain INTM mode.
- A raw 256 kB write erases main flash, so back the flash up first (`frl backup`, two reads compared) and restore with `c2kflashback.js` and that image.
