<!-- experiment
id: E351
board: BeagleY-AI 4 GB (AM67A, J722S)
date: 2026-11-14
status: works
reached: run
line: Upstream Zephyr runs on the BeagleY-AI's MCU R5F core, loaded and started from Linux by remoteproc with no flash write, and echoes RPMsg messages to a Linux program. The 28.1 kB image was running 47 ms after the start command, the rpmsg-echo channel showed up in Linux 87 ms after it, and a 16-byte message made the round trip in 224 us (median of 1,000, p99 230 us).
stop: A second start in the same boot fails with module-reset deassert -19, so each load gave one run; stock hello_world was built but not loaded.
page: none
-->
# Can Linux load Zephyr into the BeagleY-AI's R5F core and exchange messages with it?

**Short answer.** Yes. Zephyr's upstream `beagley_ai/j722s/mcu_r5f0_0` board needed no changes. A new 28.1 kB application (OpenAMP remote role, one echo endpoint) loaded through remoteproc, printed its banner into the trace buffer, announced `rpmsg-echo` to Linux and echoed 4,000 messages of 16 to 256 bytes with none lost or corrupted. The 16-byte round trip from a user-space program took 224.4 us at the median and 229.7 us at the 99th percentile. The core starts only once per boot.

Terms: [docs/vocab.md](../vocab.md). **R5F** is a Cortex-R5F core, here the MCU-domain one. **remoteproc** is the Linux framework that loads firmware into another core. **RPMsg** is a message protocol over shared-memory rings. 1 kB = 1,024 bytes.

**Question.** With nobody at the board and no flash write, can Linux on the A53 cores load a Zephyr image into the MCU-domain R5F with `remoteproc`, read its console, and talk to it over RPMsg? How big is the image, how long does the start take, and how fast is a small round trip?

**What was tried.** Code and steps: [`beagley-ai/zephyr-r5f/`](../../beagley-ai/zephyr-r5f/README.md).
- Zephyr main at a915b2f (4.5.0-rc2). The board has been upstream since 4.1; the tree also has `main_r5f0_0`, not used here. The stock board file already carries the resource table option, the mailbox and the shared-memory nodes that match the Linux carveouts.
- Built on the Mac mini (Zephyr workspace on `/Volumes/zephyr`, GCC 14.3 from SDK 0.17.4 through the cross-compile setting). `open-amp` and `libmetal` had to be fetched with `west update`.
- The app is the `openamp_rsc_table` sample reduced to one endpoint. Console is the RAM console (the resource table declares it as a trace buffer), flushed from the data cache after each print. The 2 MB window holding the vrings and the resource table is mapped non-cacheable. Tick-timer, mailbox-page and shutdown-handshake handling carry over from the earlier image that ran one app on this core, in Linux, Zephyr on the R5F and a third setup (X64, [AM67A family page](../../portability/families/am67a/README.md)).
- On the board: copy to `/lib/firmware/frl-r5f-echo.elf`, set the remoteproc `firmware` attribute, `echo start`, poll `/sys/bus/rpmsg/devices` for the channel, bind it to `rpmsg_chrdev`, ping through `/dev/rpmsgN` with a C program, `echo stop`, set the attribute back.  Only `79000000.r5f` was touched; the main R5F and both C7x cores stayed attached.

**How far it got.** Run 2026-11-14, Linux 6.12.33, Edge AI image 11.00.00.08. Rows are in `data/results/beagley-ai.csv`.

| Item | Result |
|---|---|
| Image, loadable | 28.1 kB (vectors 76 B, resource table 140 B, code and data 27.9 kB); ELF file 576 kB with debug info |
| Stock hello_world on the same board | 19.0 kB loadable, built only |
| `echo start` returns | 59 ms; kernel log powering up to now up 47.0 ms |
| rpmsg-echo channel in Linux | 87 ms after the start command; Zephyr's own uptime at endpoint up was 10 ms |
| Round trip, 16 B | median 224.4 us, p99 229.7 us, min 155.5, max 241.3 |
| Round trip, 64 B | median 233.9 us, p99 239.1 us |
| Round trip, 256 B | median 278.3 us, p99 289.6 us |
| Round trip, 16 B at real-time priority | median 224.7 us, p99 230.6 us, max 331.8 |
| Echoes | 4,000 of 4,000 matched byte for byte; 0 lost; Zephyr's own count was 4,400 including the warm-ups |
| `echo stop` | 31 ms, returns 0, kernel logs `module-reset assert failed, ret = -19` |

The round trip grows 54 us from 16 to 256 bytes, about 0.22 us per added byte; the fixed part is about 220 us. Where those 220 us go (two mailbox interrupts, the `rpmsg_char` wake-up, the Zephyr thread switch) was not split.

**Limits.**
- One load, so one run per row. The p99 inside a run is 2.2 to 2.6 percent above the median for 16 B, 64 B and the real-time run, and 4.1 percent for 256 B (289.6 against 278.3 us); the spread between loads is unknown.
- The pings ran while another job kept the Arm cores at a load average of 4.2 to 4.5. The 224 us may be lower on an idle board; real-time priority did not change the median.
- Not comparable with the 5.7 us AM62L figure: that loop runs inside a kernel module with both cores spinning on the rings.
- UART1 on the 40-pin header was not wired, so the console was the trace buffer only. No throughput, no payloads above 256 bytes, no timer-accuracy or interrupt-latency numbers.

**Findings that cost time.** Each has a question-form entry in the [AM67A family FAQ](../../portability/families/am67a/FAQ.md).
1. After `echo stop`, `echo start` fails with `module-reset deassert failed, ret = -19`. The stop itself already logged `module-reset assert failed, ret = -19`. The same happened in the earlier run on this core (X64, linked above). The cause was not found; a reboot clears it.
2. The default workspace lacks the `open-amp` and `libmetal` modules; `west update open-amp libmetal` fixes it.
3. `KERNEL_VERSION_STRING` needs `#include <zephyr/version.h>`.
4. The kernel looks for `j722s-mcu-r5f0_0-fw` at boot and logs error -2; the file is not on this image.

**The line.** Linux can load and talk to upstream Zephyr on the MCU R5F with no flash write and no hands at the board. Open: why Linux cannot restart the core in the same boot, and a latency figure on an idle board.

**Next.** Reboot the board and take two more loads for a median of three, with the other job paused; time the same path inside the kernel (a module that spins on the rings) to split the 220 us; wire UART1 and read the console from the header.
