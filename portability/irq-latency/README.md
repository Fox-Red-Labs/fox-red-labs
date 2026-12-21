# Interrupt latency on MSPM0 boards: numbers, source, raw reports and run scripts

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Raw reports: [EVIDENCE.md](EVIDENCE.md).

An interrupt reaches its handler in 25 to 36 CPU cycles at best on five MSPM0 boards, measured the same way. On four of them, builds of the same program read 3 to 7 cycles apart, and the higher readings come from the builds whose handler starts 4 bytes past a multiple of 8 in flash, so each board's number is a range. The LP-MSPM0C1104 reads 23 with a different timer. The count runs from the instruction that requests the interrupt to the first line of its handler, on a Cortex-M0+ core. The source, the build script and the run script are here, and every board builds without hardware. You need a board and a debug probe only to run an image. The run script ran on four boards on 2026-12-20 (LP-MSPM0L1306, LP-MSPM0L2228, LP-MSPM0G3519, LP-MSPM0G5187) and not on the other two.

## How the number is made

The program pends a spare interrupt line that it does not use, with `NVIC_SetPendingIRQ()`. It reads the timer just before the pend and again as the first line of the handler, and the difference is the latency. It does this 200 times and keeps the best, the worst and the count in a RAM structure (`tm`) that a debugger reads.

- The number includes the pend store, the instruction barrier after it, the exception entry, and **one timer read**. A back-to-back pair of SysTick reads costs 2 or 3 cycles in the reports below; the number is not corrected for it.
- The code runs from flash with the chip's prefetch and caches in their reset state. A flash wait state is an extra CPU cycle the chip adds to each flash read at higher clock speeds. Wait states and the place the linker gives the code in flash are both part of the number.
- The timer is SysTick on the CPU clock on every board except the MSPM0C1104.
- Each board is built at -O3, -O2 and -Os with TI Arm Clang 5.1.1.LTS. The value in the tables is the lowest result of the three builds, and the range shows the highest. Where a stored row says 3 runs, read it as these three builds. The exceptions are the L2228 row and the two G3519 rows of 2026-12-20, which record three loads of each build.

## Boards on the same test (SysTick)

| Board | Clock | Spare line | Flash wait states | -O3 / -O2 / -Os, best | Best of the three | Highest of the three | Raw report |
|---|--:|---|---|---|--:|--:|---|
| LP-MSPM0L1306 | 32 MHz, internal oscillator | 25 (I2C1) | 1, from the data sheet; the chip's `MCLKCFG` field reads 2, which [the board's FAQ](../../mspm0l1306/FAQ.md) explains is not the real setting | 25 / 28 / 25 | 25 | 28 | Yes |
| LP-MSPM0G3507 | 80 MHz, PLL | 28 (AES) | Not read from the chip | 31 / 36 / 29 | 29 | 36 | Yes |
| LP-MSPM0G3519 | 80 MHz, PLL | 28 (AES) | 2, read from the `FLASHWAIT` field on the October image (2026-10-08); not read on 2026-12-20 | 36 / 36 / 29 from this folder's build (2026-12-20, three loads each); 31 / 31 / 34 stored in October (2026-10-08) | 29 | 36 | No |
| LP-MSPM0L2228 | 32 MHz, internal oscillator | 28 (AES) | 2, the `FLASHWAIT` field reads 2 (the same field that [the L1306 FAQ](../../mspm0l1306/FAQ.md) says is not the real setting on that chip) | 37 / 33 / 33 | 33 | 37 | Yes |
| LP-MSPM0G5187 | 80 MHz, PLL | 28 (AES) | 2 | per build not kept | 36 | 40 | No |

Cycles are the number to compare. Time depends on the clock: 25 cycles is 0.78 microseconds at 32 MHz and 0.31 at 80 MHz, and the wait states do not shrink with the clock.

Where "Raw report" says No, the value is a stored result only: no read-out of that board's run exists in this copy. Where it says Yes, the read-outs are in [EVIDENCE.md](EVIDENCE.md). The L1306 and G3507 rows came from one load of each build. The L2228 row says three loads of each build agreed, and one report per build was kept.

The G3519 has three stored rows in `data/results/mspm0g3519.csv`, test `irq_latency`. Row `bare` is the October run (31 at -O3 and -O2, 34 at -Os). Row `wait-off-bare` is this folder's build on 2026-12-20 (36 at -O3 and -O2, 29 at -Os), and the table's 29 and 36 come from it. Row `wait-off-bare-aligned` is the same build with `HANDLER_ALIGN=8` (31 at -O3 and -O2). The next section says why the two dates differ.

## Handler address and the reading go together

The linker chooses the address where the handler starts in flash, and that address moves when any code placed before it changes size. In the 17 builds below that have a reading of their own, on four boards, a handler that starts 4 bytes past a multiple of 8 reads 3 to 7 cycles higher than a handler on the same board that starts on a multiple of 8. By board the step is 3 on the L1306, 4 on the L2228, 5 to 7 on the G3507 and 3 to 7 on the G3519.

On one board the handler was moved on purpose. On the G3519, `HANDLER_ALIGN=8` put the -O3 and -O2 handlers on a multiple of 8, and both readings went from 36 to 31, a step of 5. On the L1306, L2228 and G3507 the address and the reading go together in the builds that exist; no build of those boards was made with the handler moved. The G5187 has no reading per build.

| Board | Build | Handler address | Address mod 8 | Cycles |
|---|---|---|--:|--:|
| LP-MSPM0L1306 | -O3 / -O2 / -Os | 0x7e0 / 0x764 / 0x440 | 0 / 4 / 0 | 25 / 28 / 25 |
| LP-MSPM0G3507 | -O3 / -O2 / -Os | 0xe18 / 0xdac / 0x858 | 0 / 4 / 0 | 31 / 36 / 29 |
| LP-MSPM0L2228 | -O3 / -O2 / -Os | 0x7dc / 0x750 / 0x468 | 4 / 0 / 0 | 37 / 33 / 33 |
| LP-MSPM0G3519, this folder's build | -O3 / -O2 / -Os | 0xe6c / 0xe7c / 0x938 | 4 / 4 / 0 | 36 / 36 / 29 |
| LP-MSPM0G3519, `HANDLER_ALIGN=8` | -O3 / -O2 | 0xe70 / 0xe80 | 0 / 0 | 31 / 31 |
| LP-MSPM0G3519, October build (addresses from a rebuild) | -O3 / -O2 / -Os | 0xe98 / 0xea8 / 0x954 | 0 / 0 / 4 | 31 / 31 / 34 |
| LP-MSPM0G5187 | -O3 / -O2 / -Os | 0x2a14 / 0x2a24 / 0x1fdc | 4 / 4 / 4 | 36 to 40, per build not kept |

**The address does not give the whole reading.** Two builds with the handler on a multiple of 8 can still differ by 2 cycles. The G3507 reads 31 at -O3 and 29 at -Os. The G3519 reads 29 at -Os and 31 with `HANDLER_ALIGN=8` at -O3 and -O2. That difference is not explained.

**What was expected before the G3519 run.** An expected reading was written down for each of the five G3519 images of 2026-12-20, from the handler addresses, before any of them ran. The -O3 image had already read 36 earlier that day, so its 36 was a repeat. The other four were 36 at -O2, 29 or 30 at -Os, and 31 for each `HANDLER_ALIGN=8` image. The readings were 36, 36, 29, 31 and 31.

**The October G3519 row.** That image was not kept. The addresses in its table row come from a rebuild on 2026-12-20 with the same compiler and SDK and the SDK clock file as shipped. The October readings probably came from that layout; it cannot be checked. The G5187 addresses are also from a build made here, with no stored image to compare.

**Where this folder's G3519 build differs from October.** The likely reason for 36 against 31 is placement: `build_irq.sh` turns off one wait in the G3519 clock file (see What you can do). The clock set-up code gets shorter, and the -O3 handler moves from 0xe98 to 0xe6c, from a multiple of 8 to 4 past one. A build with the SDK clock file as shipped puts the handler at 0xe98, which is probably the October address: that image was not kept, and no image with the wait on ran on 2026-12-20. Why that wait did not end on the board is not found. The [G3519 FAQ](../../mspm0g3519/FAQ.md) has this under "The same interrupt-latency program reads 31 on one build and 36 on another".

**Why 4 past a multiple of 8 reads higher was not measured.** Flash is read 8 bytes at a time (one flash word). The handler's first instruction loads a constant 12 bytes after its start. When the handler starts 4 past a multiple of 8, that constant lies one flash word further away, which with wait states would cost one more flash read before the timer is sampled. That is a likely cause, not a tested one. On the G3519 the code from the timer read to the pend is the same instructions in the -O3 image with the wait on and with it off; the other boards and levels were not compared that way.

To find where your build put the handler, read its line in the linker map. The first column is the address: one that ends in 0 or 8 is a multiple of 8, and one that ends in 4 or c is 4 past one.

```bash
grep "text\..*_IRQHandler" out/irq/mspm0g3519/build-O3/timing.map
# 00000e6c    00000014     main.o (.text.AESADV_IRQHandler)
```

To put the handler on a multiple of 8, build with `IRQ_CFLAGS=-DHANDLER_ALIGN=8`. It adds `__attribute__((aligned(8)))` to the handler and changes nothing else in the source. Without it the build is unchanged. The commands are in What you can do.

## A board on a different timer

| Board | Clock | Spare line | Timer | Best of the three builds | Highest | Raw report |
|---|--:|---|---|--:|--:|---|
| LP-MSPM0C1104 | 24 MHz | 24 (I2C0) | TIMG8, 16 bits, on the CPU clock | 23 | 25 | No |

This chip's SysTick reads 0 and ignores writes ([FAQ](../../mspm0c1104/FAQ.md); checked with the debugger), so the program counts with a general-purpose timer. Reading TIMG8 is a read of a peripheral register over the bus, and reading SysTick is a read of a core register, so the one timer read inside the number may cost a different number of cycles. The value is left out of the table above for that reason, not because it looks wrong. Its row says an expected value of 25 to 29 cycles and that the 23 is not explained. The program also checks the timer against `delay_cycles(30000)` (30,010 counts), so it runs at the CPU clock. No flash wait states are recorded for this board, and no raw report exists.

## Limits to read before comparing

- **Use the range, not one build's number.** The same board moves by up to 7 cycles between builds (G3507 and G3519, 29 to 36). A change elsewhere in the program can move the handler, and on the G3519 the reading moved with it (section above).
- **The G5187 sits 7 cycles above the G3507, and the cause is not found.** Its handler is 4 past a multiple of 8 at all three levels, and its lowest value (36) equals the G3507's reading at such an address. Its values up to 40 are not explained. Both run at 80 MHz on spare line 28 with the same method. In images built here the handler is the same five instructions on both. The G5187 image is larger (0x2cb8 bytes of flash at -O3 against 0xef8, because the same program also times a sine, a cosine and a divide first), so the handler sits at a different flash address (0x2a14 against 0xe18). No G5187 image with the handler on a multiple of 8 was run, and the G5187 value was not rechecked a second way. It has no raw report.
- **The L1306 and L2228 are 8 cycles apart at the same 32 MHz.** The rows give no reason. A different wait-state setting is one candidate and was not checked.
- **Different clocks and flash wait states.** Boards run from 24 to 80 MHz. Two board rows have wait states read from a register field that the L1306 page says is not reliable.
- **Different spare lines.** The L1306 and C1104 pend an I2C line because they have no AES module. A different line can have a different vector address in flash; the effect was not measured.
- **Three boards have no raw report** (C1104, G3519, G5187). Treat their values as stored results until a run of your own gives the same line.
- **One load per build in the reports kept here.** On 2026-12-20 each image that ran was loaded three times, and every load printed the same value for `best` and for `worst`. Those images are the -O3 build on the L1306 and on the L2228, and five builds on the G3519 (What was checked). The three G5187 builds were also loaded three times each, and every load repeated: 38 at -O3, 36 at -O2, and best 38 with worst 40 at -Os.
- **Not like-for-like with other boards.** The AM243x and AM263P rows pend through TI's dispatcher in software, and the CC boards run a different program. Do not put them beside this table.

## What you can do

Build an image with no board. Run each command from the root of this repository. Tools are found the way `frl` finds them (TI's install folders, or `FRL_MSPM0_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG`). The clock file comes from your MSPM0 SDK's own example, so you need SDK 2.11.00.07. It is used as it ships, with one exception: for the G3519 the script turns off the example's wait for the clock-good flags (`SYSCTL.validateClkStatus = false`). With the wait on, the program stayed in clock set-up (`SYSCFG_DL_SYSCTL_CLK_init`) on the LP-MSPM0G3519 used here on 2026-12-20, so the measurement never started. The cause is not found, and the PLL and clock settings are untouched. With the wait off, the clock status word read 0x22202a10 in those runs, with the PLL, HSCLK and LFOSC good flags set. Output goes to `./out/irq/<board>/build-<level>/`, or under `IRQ_OUT` when you set it. Each level prints one line, `<board> -<level>: FLASH used 0x<bytes>` and then the RAM used.

```bash
portability/irq-latency/build_irq.sh mspm0g3519          # or mspm0c1104, mspm0l2228, mspm0g5187, mspm0g3507, mspm0l1306
portability/irq-latency/build_irq.sh mspm0g3519 O3       # one level only
IRQ_OUT=$PWD/out/irq-al8 IRQ_CFLAGS=-DHANDLER_ALIGN=8 portability/irq-latency/build_irq.sh mspm0g3519 O3   # handler on a multiple of 8
```

Run an image on a board you own. Plug in the board, find your probe's serial with `python3 tools/frl/frl.py detect`, back up the board with `frl` first (see docs/frl.md), and set `FRL_PROBE` to that serial. The script stops and says so when it is missing. Put your own firmware back afterwards with `frl`.

```bash
FRL_PROBE=<serial> python3 portability/irq-latency/run_irq.py mspm0g3519 out/irq/mspm0g3519/build-O3 out/run/g3519-irq
FRL_PROBE=<serial> python3 portability/irq-latency/run_irq.py mspm0g3519 out/irq-al8/mspm0g3519/build-O3 out/run/g3519-irq-al8   # the HANDLER_ALIGN=8 image
```

A run prints `R,irq,<board>,<build>,best=<cycles>,worst=<cycles>,samples=200,cpuclk_hz=<hz>`. Compare `best` with the same level's value in the tables, for example the G3519's 36 at -O3, or 31 for the `HANDLER_ALIGN=8` image. If your tools place the handler at another address, expect a different reading within the board's range; the `grep` line in the section on handler address shows where it is. A value outside the range points at a different build, clock or SDK. A `samples` count below 200 means some samples were skipped because the timer wrapped.

## What is here

| Path | What |
|---|---|
| `irq_timing.c` | The program for the C1104, G3519, G3507, G5187 and L2228 |
| `boards/<board>.h` | What differs per board: the spare line and handler name, the timer, the pin it toggles, how it idles. The C1104's file holds its TIMG8 timer |
| `bench_timer.h` | The SysTick cycle counter used by the other boards |
| `build_irq.sh` | One build for the six boards |
| `run_irq.py` | Loads an image and reads `tm` over the probe |
| `EVIDENCE.md` | The raw reports |

The L1306 builds the program that already ships in `mspm0l1306/bench/timing/main.c`; `build_irq.sh` compiles that file in place and does not copy it. The same file also times GPIO toggling and a timer read; those fields are not part of the interrupt row.

## What was checked

On a MacBook (Apple Silicon, macOS 26.5), with the MSPM0 SDK 2.11.00.07, SysConfig 1.28.1 and TI Arm Clang 5.1.1.LTS, from this repository's `build_irq.sh`:

The stored images, the linker maps and the `bench/timing/main.c` files of the G3519, G5187 and C1104 are not in this copy, so the last column is a record of what was compared, not a step you can repeat.

| Board | Built at -O3, -O2, -Os | Flash used, bytes | Against a stored build |
|---|---|---|---|
| LP-MSPM0L1306 | Yes | 2,192 / 2,000 / 1,200 | Flash image byte-identical to the stored image at all three levels, and the stored linker maps give the same sizes |
| LP-MSPM0G3507 | Yes | 3,832 / 3,656 / 2,296 | Flash image byte-identical to the stored image at all three levels; the stored map's RAM figure is larger by exactly the stack difference (the stored build reserved 4 kB, this one 0.5 kB) |
| LP-MSPM0L2228 | Yes | 2,192 / 1,984 / 1,240 | Flash image byte-identical to the stored image at all three levels |
| LP-MSPM0G3519 | Yes | 3,936 / 3,952 / 2,600 | No stored image or map. With the clock wait left on, each build is 40, 40 and 32 bytes larger and identical to the image built from the board's own `bench/timing/main.c` |
| LP-MSPM0G5187 | Yes | 11,448 / 11,464 / 8,840 | No stored image or map. Identical to the image built from the board's own `bench/timing/main.c` |
| LP-MSPM0C1104 | Yes | 2,352 / 2,144 / 1,352 | No stored image or map. Identical to the image built from the board's own `bench/timing/main.c` |

Run on boards on 2026-12-20 with `run_irq.py`, three loads of each image, each board backed up first and restored after:

| Board | Image | Read, best and worst | Table value for that build |
|---|---|--:|--:|
| LP-MSPM0L1306 | -O3 | 25 | 25 |
| LP-MSPM0L2228 | -O3 | 37 | 37 |
| LP-MSPM0G3519 | -O3, -O2, -Os | 36, 36, 29 | 36, 36, 29 (these runs are the table) |
| LP-MSPM0G3519 | `HANDLER_ALIGN=8`, -O3 and -O2 | 31, 31 | 31, 31 |
| LP-MSPM0G5187 | -O3, -O2, -Os | 38, 36, 38 to 40 | 36 to 40, per build not kept |

Not run from this copy: the G3507 and C1104. The script's decoding of the RAM words was also checked on the stored reports for the G3507, L1306 and L2228. The logs of the 2026-12-20 runs are not in EVIDENCE.md.
