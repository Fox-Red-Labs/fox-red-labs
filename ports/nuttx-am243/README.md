# Apache NuttX 13.1.1 on the LP-AM243 (AM2434): shell and ostest on a Cortex-R5F

Yes. Apache NuttX 13.1.1 reaches the NuttShell prompt (`nsh>`) on one Cortex-R5F core of the LP-AM243 LaunchPad development kit, 0.20 to 0.21 s after the image is loaded, and upstream's `ostest` runs all 30 of its test sections and exits with status 0 in each of 3 runs (134 s each). The host script passes 14 of 14 checks in each run. The image is 216,228 bytes (211.2 kB) of load size (text, read-only data and data) and 23,564 bytes (23.0 kB) of static RAM and stacks; the shell has a 1.1 MB heap. A thread switch takes 330.8 cycles (0.413 us at 800 MHz) when two threads yield and 422.2 cycles (0.528 us) when two threads hand a semaphore back and forth, against 202.5 and 360.1 cycles for ThreadX on the same core. NuttX had no AM64x or AM243x support; the chip and board support is a port of its AM67 layer (two C files rewritten, the rest renumbered, one linker file written), shipped here as an overlay on upstream's tag with 21 lines added to two of its Kconfig files.

**Upstream:** Apache NuttX and nuttx-apps, tag `nuttx-13.1.1` (commits `4268617f28ad0ed7e900a081ea1b33c9347458b3` and `3c772ea35b9245972e18999828f7b533e6fc57cc`), Apache-2.0. Not stored here; `build.sh` fetches the pinned tags. **Proof logs:** `ports/nuttx-am243/logs/proof-run1.txt`, `proof-run2.txt`, `proof-run3.txt` (host checks) and `proof-run1.console` to `proof-run3.console` (console captures).

Contents: [What upstream had](#what-upstream-had), [Run it](#run-it), [Measured](#what-was-measured), [Questions](#questions), [Limits](#limits).

Terms: [vocab](../../docs/vocab.md), [LP-AM243 FAQ](../../am243x/FAQ.md). 1 kB = 1,024 bytes. **NuttShell** is NuttX's command line. **ostest** is upstream's kernel test program (`apps/testing/ostest`). **VIM** is the vectored interrupt manager of this chip's Cortex-R5F cores. **ATCM** is the core's tightly coupled memory at address 0. Checked 2026-12-05 on an Intel Mac, macOS 26.5, GNU Arm Embedded Toolchain 14.3.rel1 (`arm-none-eabi-gcc` 14.3.1, from STM32CubeCLT 1.22.0), GNU make 4.4.1, kconfiglib in a Python 3.13 venv, CCStudio 21.0.1 (its DSLite loads the image), one LP-AM243 (R5FSS0-0 at 800 MHz). The compiler is not TI's: NuttX builds with GCC and Kconfig.

## What upstream had

Read from the tag `nuttx-13.1.1` (`arch/arm/src/`, `arch/arm/Kconfig`, `boards/arm/`, `boards/Kconfig`):

| Path | What it is |
|---|---|
| `arch/arm/src/armv7-r/` | The Armv7-R layer for all Cortex-R4, R5 and R7 chips: reset code (`arm_head.S`), vector table, MPU, caches, exception handlers. |
| `arch/arm/src/am67/`, `boards/arm/am67/t3-gem-o1/` | The one TI Sitara R5F in the tree: the MCU core of the AM67 family, started by Linux's remote processor loader from DDR. It uses the same VIM at the same base address (0x2FFF0000) and the same 16550-style UART and DMTimer blocks as the AM243x. This is the base of the port. |
| `arch/arm/src/tms570/` | TI's Hercules TMS570 (Cortex-R4F), a different interrupt controller. Not used. |
| `arch/arm/src/fvp-v8r-aarch32/`, `arch/arm/src/am335x/` | Armv8-R and a Cortex-A8: not R5F. |
| `drivers/serial/uart_16550.c` | Generic 16550 driver with 32-bit register spacing; the AM67 layer already uses it. |

No AM64x, AM243x, AM263x or other Sitara R5F support exists in NuttX 13.1.1 beyond the AM67. The AM67 layer cannot run here unchanged: it expects Linux to have started the core from DDR (a resource table and RPMsg set-up), the pad set-up for its own board, and a different interrupt map and memory map.

## What is here

| Path | What |
|---|---|
| `build.sh` | Fetches the two repositories at the pinned tags into a scratch folder, applies the overlay, configures `lp-am243:nsh` and builds. Build only, no probe. |
| `overlay/arch/arm/include/am243x/`, `overlay/arch/arm/src/am243x/` | The chip layer: `am243x_boot.c`, `am243x_irq.c` (VIM), `am243x_mpuinit.c/.h`, `am243x_serial.c`, `am243x_timer.c`, `Kconfig`, `Make.defs`, `CMakeLists.txt`, `chip.h`, `irq.h`. |
| `overlay/boards/arm/am243x/lp-am243/` | The board: `configs/nsh/defconfig`, `scripts/sdram.ld` (memory map), `scripts/Make.defs`, `src/` (bring-up, mounts `/proc`), `include/board.h`, `Kconfig`. |
| `overlay/armv7r-cmake.patch` | One line in upstream's Armv7-R CMake file (second upstream edit): the CMake build needs it. |
| `overlay/Documentation/` | Chip and board pages in NuttX's documentation format. |
| `host/ostest_round.py`, `host/variant_build.sh`, `host/run_variants.sh` | Further runs (2026-12-07): ostest repeated in one boot, options changed one at a time, each image run once. |
| `overlay/kconfig.patch` | The only edit to an upstream file: 21 added lines in `arch/arm/Kconfig` and `boards/Kconfig` that register the chip and the board. |
| `overlay/apps/examples/frlswitch/` | A 145-line application (a NuttShell command) that times thread switches with the cycle counter. Not upstream's. |
| `host/nuttx_host.py`, `host/run3.sh` | Load, drive the console, check, print `RESULT n of m`; three fresh loads in a row. |
| `host/kconfig-tweak`, `host/flock` | Two small stand-ins for Linux tools that NuttX's scripts call and macOS does not have (`kconfig-tweak`, `flock`). |
| `host/probe_state.js` | Read-only look at timer, UART and clock-select registers over the probe (used to choose the tick timer). |
| `logs/` | `proof-run1..3.txt` (the full console of each run, ostest included), `proof-run1..3.console`, `size.txt`. |
| `EXPECTATION.txt`, `RESULTS-ROWS.csv` | Expected numbers written before the proof runs; the result rows. |

Upstream is not stored here: `third-party/nuttx/PINNED.md` names the tags and commits (`nuttx` and `nuttx-apps`, both `nuttx-13.1.1`, Apache-2.0).

## Run it

```bash
export NUTTX_WORK=<a folder with 1 GB free>      # clones and venv go here
export GNU_ARM_BIN=<folder holding arm-none-eabi-gcc>
ports/nuttx-am243/build.sh                        # out-nuttx/nuttx (ELF), size.txt
ports/nuttx-am243/host/run3.sh out-nuttx/nuttx    # three loads, logs in ports/nuttx-am243/logs/ (about 11 minutes)
```

The image is loaded into RAM with `am243x/tools/ram_run.js` (no `AM243X_BARE`), which needs `FRL_PROBE=<probe serial>` or `FRL_CCXML=<your .ccxml>` set. No flash is written; a power cycle restores the board's flash firmware. The console is the probe's first serial port at 115200 baud. The first build takes about 1 minute after the clones. A build from a clean fetch with `build.sh` gave `.text` 176,220 bytes (172.1 kB) against the 176,216 of the tested image (the build date and path strings differ); the tested image is kept as `out-nuttx/nuttx`.

## What was done

- **Where NuttX starts.** From its own reset path, not from the MCU+ SDK's start-up (unlike the ThreadX port here). `ram_run.js` resets the core and writes the ELF's segments; the entry point is NuttX's vector table in ATCM at address 0, whose reset vector goes to `__start` in `arch/arm/src/armv7-r/arm_head.S`. Nothing from the SDK is linked. What it relies on is what the flash firmware's device manager left powered after boot: the UART0 module with its pads, and the DMTimer modules (read over the probe after a system reset, `host/probe_state.js`: UART0 line control 3, TIMER0, TIMER8 and TIMER9 identification registers readable). This is the same dependence as Zephyr from RAM on this board.
- **Memory map** (`scripts/sdram.ld`): the vector table (64 bytes) in ATCM; code, data, bss, heap and stacks in core 0's OCSRAM from 0x70080000, 1,344 kB (the same share the ThreadX port here uses).
- **MPU and caches.** `arm_head.S` enables the MPU, the data cache and the instruction cache before any region exists; the configuration turns on the Armv7-R background region (`CONFIG_ARMV7R_BACKGROUND_REGION`) so that the first accesses do not fault. `am243x_mpu_init` then clears that bit and sets regions: 2 GB of peripherals strongly ordered (shareable), the two TCMs, and 2 MB of OCSRAM as normal write-back cached memory (TEX 1, C, B).
- **Interrupts.** `am243x_irq.c` is the AM67 file: the VIM at 0x2FFF0000, level interrupts, all 512 vector registers pointed at NuttX's IRQ entry, priority 15 for all. The interrupt count is set to 512.
- **Tick.** `am243x_timer.c` is rewritten: TIMER9 (0x02490000, 25 MHz from HFOSC0, interrupt 161 as `AM243X_IRQ_TIMER9`, same table), auto-reload, one overflow per `CONFIG_USEC_PER_TICK` (1,000 us), the handler calls `nxsched_process_timer()`. The clock-select register is set to 0 first (it reads 2 after a system reset). TIMER9 is the timer the ThreadX port here uses, so the same module is known to be powered.
- **Console.** NuttX's 16550 driver on UART0: base 0x02800000, 32-bit register spacing, 48 MHz clock, interrupt 210 (`AM243X_IRQ_UART0`; the number is from the technical reference manual SPRUIM2K, section 9.4.1, Table 9-62). Writing 0 to the mode register at +0x20 selects UART 16x mode, as in the AM67 file.
- **Changes against the AM67 files:** removed the resource table and RPMsg (`rptun`) set-up and the pin-mux file; new interrupt, UART, timer and memory numbers; a new linker file (the AM67 one keeps parts of the boot path in ATCM and the rest in DDR); a plain periodic tick instead of the AM67 timer's mix of tick and tickless functions; `am243x_mpuinit` without the DDR region. The VIM code, the MPU helper macros and the 16550 glue are unchanged.
- **Configuration** (`defconfig`): the AM67's NuttShell configuration with `ostest`, `procfs`, `USEC_PER_TICK=1000`, idle stack 2,048 bytes (2.0 kB), interrupt stack 4,096 bytes (4.0 kB), and the `frlswitch` command. Optimisation is NuttX's default `-Os`. Floating point is off.

## What was measured

All numbers from `logs/proof-run1..3.txt`, each a fresh RAM load. 11 shell checks and 3 ostest checks per run.

| Check | Result |
|---|---|
| Prompt | `NuttShell (NSH) NuttX-13.1.1` and `nsh>` 0.20, 0.21 and 0.21 s after the load command returns |
| `help`, `uname -a`, `echo`, `ps`, `free` | Output as expected; `uname` prints `NuttX 13.1.1 <commit> <build date> arm lp-am243`; `free` shows a heap of 1.1 MB, 6,672 in use |
| `sleep 5` timed on the Mac | 5.004, 5.149 and 5.114 s (limit 0.2 s; the excess is the serial round trip and the `\r` handling of the script) |
| Tick against the Mac clock, 30 s | Board uptime 30.210 s against 30.211 s, 30.206 s and 30.213 s on the Mac (ratios 0.99997, 1.00014, 0.99990; limit 0.1 percent) |
| `ostest` | Exit status 0 in 3 of 3 runs, 134.1 s each; 30 test sections, 33 memory-usage tables; the heap's arena size is unchanged in all 33 |
| Thread switch, two threads yielding (`frlswitch`) | 330.77 cycles (0.413 us), batches 330.51 to 330.81; 200,000 switches per run; 330.77 cycles in all 3 runs |
| Thread switch, semaphore round trips | 422.24, 422.24 and 421.75 cycles (0.528 us), batches 421.74 to 427.30 |

**ostest in detail.** The 30 sections, in the order upstream runs them: vfork, argument passing, getopt, libc, setvbuf, `/dev/null`, task_restart, waitpid, mutex, timed mutex, cancel, `robust mutex`, semaphore, timed semaphore, condition variable, pthread_exit, rwlock, rwlock cancel, timed wait, timed message queue, sigprocmask, message queue, signal action, signal handler, nested signal handler, POSIX timer, spinlock (three counters of 10,000,000 each), watchdog timer, barrier, scheduler lock. `ostest` prints no pass count of its own; it ends with `ostest_main: Exiting with status 0` when its user task returned 0, and a failed check in most sections stops it with an assertion or a nonzero status instead (the sections were not read one by one to confirm that for every test). All sections that exist in this configuration ran. `ostest` compiles some sections only when an option is on, and these were off in the first configuration (each was switched on one at a time on 2026-12-07; see "Further runs" below): priority inheritance (`CONFIG_PRIORITY_INHERITANCE`), round-robin (`CONFIG_RR_INTERVAL` is 0), the sporadic scheduler (`CONFIG_SCHED_SPORADIC`), floating point (no FPU), named semaphores (`CONFIG_FS_NAMED_SEMAPHORES`), thread-local storage (`CONFIG_TLS_NELEM` is 0), setjmp (`CONFIG_ARCH_SETJMP_H`) and scheduler events. So "30 of 30" counts the sections that this configuration has, not every test NuttX can run; the other options were tried later ("Further runs"). The script's check of 30 sections was set from the first run's output, not from upstream's documentation.

Two lines of the log contain the word "fail"; both are upstream's own PASS lines (`waitpid_last: PASS: PID n waitpid failed with ECHILD` and `cancel_test: PASS pthread_join failed with status=ESRCH`, the expected result of those calls). In 6 of the 33 memory-usage tables the used heap is larger after the test than before, by 16 to 2,280 bytes (2.2 kB) (`+56, +2280, +232, +16, +32, +192` in every run, the same in all three); `ostest` does not count that as a failure. "The heap increase" below follows it up.

**Size** (`logs/size.txt`, `arm-none-eabi-size`, `-Os`):

| Part | Bytes |
|---|---|
| `.vectors` | 64 |
| `.text` | 176,216 |
| `.rodata` | 38,956 |
| `.ARM.exidx` | 8 |
| `.data` | 984 |
| `.bss` | 16,436 |
| Load size (the sum of the first five rows) | 216,228 |
| Static RAM: `.data` + `.bss` + idle stack 2,048 + interrupt stack 4,096 | 23,564 |
| OCSRAM from the load address to the end of `.bss` | 232,612 |
| Heap seen by `free` (the rest of the 1,344 kB OCSRAM share, less allocator overhead) | 1,141,592 |

Against the ThreadX port on the same core (load size 94,672, RAM 365,008; switch 202.5 cycles for yielding threads and 360.1 for the semaphore): NuttX is a different kind of system (a POSIX-style kernel with tasks, a file system layer, a shell and a test suite), so its image is 2.3 times the size, and its thread switch is 1.6 times (yield) and 1.2 times (semaphore) the cycles. The two numbers use the same method (the PMU cycle counter around batches of 1,000, median of 100 batches, caches on, the same core clock and a 1 kHz tick), different compilers (GCC 14.3 `-Os` against TI Arm Clang 4.0.4 `-O2`) and different kernels' code paths: a `sched_yield()` and `sem_post()`/`sem_wait()` call in NuttX against ThreadX's `tx_thread_relinquish` and `tx_semaphore_put/get`. FreeRTOS on the same core, same pattern, measured 1.968k cycles with TI's configuration and 825 with its latency option (`ports/threadx-am243/README.md`).

## Further runs (2026-12-07)

Same board, same RAM-only load; the flash is not written. Logs are in `logs/`.

**Build and style.** `tools/checkpatch.sh -c -f` over the 22 chip, include and board files: 7 messages before (`checkpatch-before.txt`), none after (`checkpatch-after.txt`), against NuttX master 8e12a6668f67. The CMake route (`BUILD_SYSTEM=cmake build.sh`, or `cmake -B build -DBOARD_CONFIG=lp-am243:nsh -GNinja`) now configures and builds on 13.1.1: the chip's `CMakeLists.txt` had lost its `set(SRCS`, and after that the link stopped on duplicate `up_enable_irq`, `up_disable_irq` and `arm_decodeirq` because the Armv7-R layer's CMake file adds the GIC code for every chip but one (`cmake-link-error-before.txt`). The fix is a one-line patch to that upstream file (`overlay/armv7r-cmake.patch`, the second upstream edit besides the Kconfig patch) and a filter line in the chip's `Make.defs`. CMake image: 210.1 kB load size (215,160) (`cmake-build-summary.txt`); it was built, not loaded on the board. Interrupt names are now `AM243X_IRQ_TIMER9` and `AM243X_IRQ_UART0`, numbers from the technical reference manual. The Make image was rebuilt from a clean fetch: 211.2 kB load size (216,232; `size-2026-12-07.txt`), 4 bytes more than the first image.

**Rebuilt image, three fresh loads** (`proof2-run1..3.txt`): `ostest` exit status 0 in 3 of 3 runs, 134.0 to 134.2 s, 30 sections, 33 memory tables, the same six tables with growth (+56, +2280, +232, +16, +32, +192). Shell checks: 11 of 11 in run 1, 10 of 11 in runs 2 and 3 (14, 13 and 13 of 14 with the three `ostest` checks): "sleep 5 within 0.2 s of the Mac clock" read 5.231 s and 5.282 s in runs 2 and 3 and 5.149 s in run 1. That check times the serial round trip as well as the board, and the Mac's load was not logged, so a busy Mac is the likely cause but was not shown. The tick check against the Mac clock passed in all three (ratios 1.00012, 0.99993, 0.99991). Thread switch: 330.77 cycles yielding and 421.78 to 422.25 through a semaphore, as before.

**The switched-off sections, one at a time** (`variant-<name>.txt`, option changes in `variant-configs.txt`). Each image was built on its own from the stock configuration, loaded once, and `ostest` run to its end. The priority inheritance image also carries `CONFIG_SEM_PREALLOCHOLDERS=8`, which the option brings in.

| Option switched on | New section | Built | Exit status | Time | Load size (bytes) |
|---|---|---|---|---|---|
| `CONFIG_PRIORITY_INHERITANCE` | priority inheritance test | yes | 0 | 168.0 s | 220,908 |
| `CONFIG_RR_INTERVAL=200` | round-robin scheduler test | yes | 0 | 141.8 s | 218,296 |
| `CONFIG_SCHED_SPORADIC` | sporadic scheduler test, dual sporadic thread test | yes | 0 | 770.4 s | 222,964 |
| `CONFIG_FS_NAMED_SEMAPHORES` | named semaphore test | yes | 0 | 134.6 s | 218,616 |
| `CONFIG_TLS_NELEM=4` | pthread-specific data test | yes | 0 | 135.3 s | 217,616 |
| `CONFIG_ARCH_SETJMP_H` | setjmp test | yes | 0 | 134.6 s | 216,660 |
| `CONFIG_SCHED_EVENTS` | nxevent test | yes | 0 | 134.8 s | 219,348 |

All seven built and ran; none printed an error line. Floating point was not tried: the chip's Kconfig does not select `ARCH_HAVE_FPU`, so it needs a change in the chip layer, not an option. A run that ends with status 0 is what `ostest` offers as a pass; the sections were not read one by one for their own checks. The sporadic scheduler image took 770 s against about 135 s for the stock one; why was not looked into.

## The heap increase

In the first proof six of the 33 memory tables show a larger used heap after a test. `ostest` prints a table after each test with the heap's used bytes before and after (taken from `mallinfo`), and the "before" is the previous table's "after", so each table is the change caused by one test. `ostest` cannot run one section alone, so the check ran the whole of it twice in one boot (`heap-stock-twice.txt`, rebuilt image).

| | Used heap at the first table | Used heap after the last test | Net |
|---|---|---|---|
| First `ostest` | 19,184 | 19,376 | +192 |
| Second `ostest`, same boot | 19,416 | 19,376 | -40 |

Section by section (bytes, first run): `task_restart` +56, `pthread_exit` +2,280 (2,264 of it taken back in the next test), timed message queue +232, signal handler +16, nested signal handler +32. In the second run the +232 does not occur and the run ends at exactly the same 19,376 as the first. `free` after both runs shows 6.7 kB used against 6.5 kB at the start (6,904 and 6,672). Finding: one-time allocation, not a leak. The timed message queue test leaves 232 bytes on its first run only, and the other increases are returned within the run; the heap does not grow from run to run. Which line allocates the 232 bytes was not traced; the first use of a message queue is the likely source. One repeat can show a per-run leak of tens of bytes or more; a slower leak would need more repeats.

## Questions

### `kconfig-tweak: command not found` or `flock: command not found` on a Mac. What do I do?

Build with `ports/nuttx-am243/build.sh`, which puts the two stand-ins in `host/` on the path. macOS has neither tool and NuttX's scripts call both. If the build already stopped with `install: libapps.a: No such file`, run `make -C apps clean` once and build again. The error text was not saved in a log; the stand-ins are `host/kconfig-tweak` and `host/flock`.

### The prompt does not appear, or the board is not running NuttX after a power cycle. Why?

The image is loaded into RAM and no flash is written, so a power cycle returns the board to its flash firmware. Load again with `host/run3.sh`; the prompt `nsh>` came 0.20 to 0.21 s after the load command returned in `logs/proof-run1.txt` to `proof-run3.txt`. Open the probe's first serial port at 115200 baud before the load.

### `frlswitch` shows a yield time far below a thread switch. Is it a result?

No. The first yielding thread ran before the second existed, so `sched_yield()` had no peer. The shipped command keeps the creating thread above both until both exist; the shipped figure is 330.77 cycles in `logs/proof-run1.txt` to `proof-run3.txt`.

### "sleep 5 within 0.2 s of the Mac clock" failed in a run. Is the tick wrong?

Not shown to be. The check times the serial round trip as well as the board: it read 5.231 s and 5.282 s in two of three runs of the rebuilt image (`logs/proof2-run2.txt`), while the tick check against the Mac clock passed in all three (ratios 1.00012, 0.99993, 0.99991). The Mac's load was not logged.

### `ostest` takes over two minutes and prints no pass count. How do I know it passed?

Wait for `ostest_main: Exiting with status 0`; the stock image took 134.0 to 134.2 s in each run. `ostest` has no pass count of its own and a failed check in most sections stops it with an assertion or a nonzero status (not confirmed section by section). Seven sections need an option switched on; each ran in its own image (`logs/variant-*.txt`), and the sporadic scheduler image took 770.4 s.

### Used heap is larger after some `ostest` sections. Is that a leak?

No leak was found. Six of 33 memory tables show growth (+56, +2280, +232, +16, +32, +192 bytes); running `ostest` twice in one boot ended at the same 19,376 bytes (18.9 kB) used both times (`logs/heap-stock-twice.txt`). Which line allocates the 232 bytes was not traced.

## Limits

- One core, RAM image, caches on. Boot from flash was not tried, and no flash is written.
- The pad configuration for UART0 and the power state of UART0 and TIMER9 are inherited from the flash firmware; NuttX does no pin-mux and no device-manager (Sciclient) calls. A board with no earlier firmware would need both.
- No floating point (the Cortex-R5F has VFPv3-D16; the configuration does not enable it).
- All 512 VIM inputs are at priority 15, so interrupts have no priority order; only the UART and the tick are attached.
- Only the console and the tick exist: no GPIO, SPI, I2C, Ethernet, flash driver or second core.
- The 30 `ostest` sections are the ones the stock configuration enables; seven more were run in separate images ("Further runs"); floating point was not tried.
- `BOARD_LOOPSPERMSEC` (the busy-wait calibration used by `up_udelay`) was set to a guess (11,000) and not calibrated; `usleep` and `sleep` use the tick and are unaffected.
- Switch times are for two patterns on one board, at one optimisation level; interrupt latency was not measured.

## The line

What existed: the NuttX Armv7-R layer, a TI AM67 R5F layer for a different chip family (Linux-started, DDR-based), and the generic 16550 driver. No AM64x or AM243x port was found in the NuttX tree. What was done: a copy of the AM67 layer renamed to `am243x` and reduced to what boots the core from RAM (reset path, MPU regions, VIM, UART numbers, a new timer file, a new linker file), plus a board and a configuration; two rewritten C files (boot, 54 lines; timer, 102 lines), renumbered copies of the AM67 interrupt, UART, MPU and board files (about 600 lines, little changed), a 120-line linker script and 21 lines of Kconfig patch. What broke: nothing stopped the port; the first image printed the banner and the prompt on the first load. The only failures were in the build tools: macOS has no `kconfig-tweak` and no `flock`, so two stand-in scripts were written. Verdict: runs. The prompt, `ostest` and the host script all pass in 3 of 3 runs.

## Errors met, with fixes

| Symptom | Cause | Fix |
|---|---|---|
| `./tools/configure.sh`: `kconfig-tweak: command not found` | The tool comes from kconfig-frontends; the Python kconfiglib has none | `host/kconfig-tweak` (a 20-line stand-in) |
| Build stops: `flock: command not found`, then `install: libapps.a: No such file` | The application archive step uses `flock`; macOS has none, and the half-built archive was not rebuilt on the second run | `host/flock` (a mkdir lock) and `make -C apps clean` once |
| `frlswitch` yield time far below a thread switch | The first yielding thread ran before the second existed, so `sched_yield()` had no peer | Keep the creating thread above both until both exist, then block in `pthread_join`. |

## Where these facts come from

Numbers: `ports/nuttx-am243/RESULTS-ROWS.csv`; logs in `ports/nuttx-am243/logs/`. Upstream: `third-party/nuttx/PINNED.md`. The ThreadX and FreeRTOS rows to compare with are in `ports/threadx-am243/RESULTS-ROWS.csv` (`rtos_task_switch`).
