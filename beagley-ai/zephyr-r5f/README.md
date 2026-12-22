# Run Zephyr on the BeagleY-AI (AM67A) MCU R5F core and talk to it from Linux

**Short answer.** Build upstream Zephyr for `beagley_ai/j722s/mcu_r5f0_0`, copy the ELF into `/lib/firmware` on the board under a new name, point the MCU R5F's remoteproc at it and write `start`. A 28.1 kB image printed its banner in the trace buffer and announced an RPMsg channel to Linux 87 ms after the start command. A 16-byte message made the round trip from a Linux program in 224 us (median of 1,000, p99 230 us). Nothing is written to flash. The core starts once per boot: after a stop Linux refuses to load it again until the board reboots.

Terms: [docs/vocab.md](../../docs/vocab.md). **R5F** is a Cortex-R5F core; this one is the MCU-domain core, `79000000.r5f`. **remoteproc** is the Linux framework that loads firmware into another core and starts it. **RPMsg** is a message protocol over shared-memory rings; **OpenAMP** is the library that implements it in Zephyr. **Trace buffer** is a memory region Linux shows in debugfs. 1 kB = 1,024 bytes (the sizes below are bytes).

Checked 2026-11-14 on a BeagleY-AI 4 GB with BeagleBoard Edge AI image 11.00.00.08 (Linux 6.12.33), Zephyr main at commit a915b2f (4.5.0-rc2), arm-zephyr-eabi GCC 14.3.0, built on an Apple silicon Mac.

## Results

| What | Value | Where |
|---|---|---|
| Zephyr support | `beagley_ai/j722s/mcu_r5f0_0` and `main_r5f0_0` boards, upstream since Zephyr 4.1 (release notes list `beagley_ai`) | Zephyr tree, `boards/beagle/beagley_ai/` |
| Image, loadable segments | 28.1 kB (vectors 76 B, resource table 140 B, code and data 27.9 kB; 48.0 kB in RAM with bss) | `logs/elf-sizes.txt` |
| Image, ELF file with debug info | 576 kB | `logs/run-1.log` (kernel log) |
| Stock `hello_world`, same board, RAM console | 19.0 kB loadable (built, not loaded) | `logs/elf-sizes.txt` |
| `echo start` returns | 59 ms (kernel log: powering up to now up 47.0 ms) | `logs/run-1.log` |
| rpmsg-echo channel visible in Linux | 87 ms after `echo start`; Zephyr reports endpoint up at 10 ms of its own uptime | `logs/run-1.log` |
| Round trip, 16 B | median 224.4 us, p99 229.7 us, min 155.5, max 241.3 (1,000 of 1,000 matched) | `logs/ping-16.raw` |
| Round trip, 64 B | median 233.9 us, p99 239.1 us | `logs/ping-64.raw` |
| Round trip, 256 B | median 278.3 us, p99 289.6 us | `logs/ping-256.raw` |
| Round trip, 16 B, ping process at real-time priority 50 | median 224.7 us, p99 230.6 us, max 331.8 | `logs/ping-16-rt.raw` |
| `echo stop` | 31 ms, returns 0; the kernel then logs `module-reset assert failed, ret = -19` | `logs/run-1.log` |

Every number is in `data/results/beagley-ai.csv` (`ipc_roundtrip_us`, `rproc_image_bytes`, `rproc_start_ms`).

Method and limits:

- One load, 4,000 timed round trips in four runs of 1,000 after 100 warm-ups each. The core cannot be started a second time in one boot, so there is no median of three loads. The spread inside a run is small (p99 is 2.2 to 2.6 percent above the median for 16 B, 64 B and the real-time run, and 4.1 percent for 256 B); the spread between loads is not known.
- The time runs from `write()` to the return of `read()` in a C program through `/dev/rpmsgN` (rpmsg_char), so it includes the syscall, two mailbox interrupts, the Linux wake-up and the Zephyr thread switch. It is not a kernel-to-core figure; do not compare it with the 5.7 us in-kernel round trip of the AM62L ([E250](../../docs/experiments/2026-10-24-am62l-linux-zephyr-link.md)), which is a different path.
- The board's four Arm cores were busy with another job (load average 4.2 to 4.5) during the pings.
- The message sizes are payload bytes; each message adds a 16-byte RPMsg header.
- Start times come from `date` around the sysfs write and from the kernel log, with a 10 ms polling step for the channel.

## Build

On a Mac or Linux machine with the Zephyr workspace and the Arm compiler of `mspm0g3507/zephyr/setup.sh` (Zephyr SDK 0.17.4's `arm-zephyr-eabi`, used through the cross-compile setting; no spaces in the path):

```
cd <zephyr workspace> && west update open-amp libmetal      # not fetched by the default setup
beagley-ai/zephyr-r5f/build.sh                              # builds build-hello and build-echo
```

`build.sh` builds the stock `samples/hello_world` with the RAM console (no UART) and the echo app in `app/`. The echo app is Zephyr's `openamp_rsc_table` sample cut down to one `rpmsg-echo` endpoint that answers every message, with the board quirks below. `out/frl-r5f-echo.elf` is the image that ran (sha256 `2617b35535587724d9253deea1ecf0377909c9d69cc337ddf8804830555ec31b`).

What the app changes on the upstream board:

- A device tree overlay disables UART1 and drops the console properties, so `printk` goes to Zephyr's RAM console. The upstream resource table (`CONFIG_OPENAMP_RSC_TABLE`) already declares `ram_console_buf` as a trace buffer.
- After each print the app flushes the console buffer out of the data cache; without that Linux reads a stale buffer.
- Linux's vrings and message buffers (`a1000000`, 1 MB) and the resource table (`a1100000`, 1 MB) sit in a 2 MB window that the app maps non-cacheable with one MPU region, since both cores write them.
- The tick timer needs its compare-enable bit set again after `ti_dmtimer` init (the timer is write-posted), and the mailbox page `29010000` needs a device-memory MPU region. Both are carried over from the earlier image that ran one app on this core, in Linux, Zephyr on the R5F and a third setup (X64, [`portability/families/am67a/README.md`](../../portability/families/am67a/README.md)).
- The app answers Linux's stop request (`0xFFFFFF14`) on the mailbox with `0xFFFFFF15` and sleeps, so `echo stop` returns in 31 ms.

## Load and talk to it (as root on the board)

`linux/run.sh` runs all of this and prints timings; the steps are:

```
RP=$(dirname $(grep -l '^79000000.r5f$' /sys/class/remoteproc/*/name))   # the number changes per boot
cat $RP/state                                  # offline
cp frl-r5f-echo.elf /lib/firmware/             # a new name; leave j722s-* files alone
echo frl-r5f-echo.elf > $RP/firmware
echo start > $RP/state
cat /sys/kernel/debug/remoteproc/$(basename $RP)/trace0
ls /sys/bus/rpmsg/devices | grep rpmsg-echo    # virtio3.rpmsg-echo.-1.1024
D=/sys/bus/rpmsg/devices/virtio3.rpmsg-echo.-1.1024
echo rpmsg_chrdev > $D/driver_override
echo virtio3.rpmsg-echo.-1.1024 > /sys/bus/rpmsg/drivers/rpmsg_chrdev/bind   # creates /dev/rpmsgN
gcc -O2 -o rpmsg_ping linux/rpmsg_ping.c && ./rpmsg_ping /dev/rpmsgN 16 1000
echo stop > $RP/state
echo j722s-mcu-r5f0_0-fw > $RP/firmware        # the name it had before
```

The trace buffer after the start reads:

```
*** Booting Zephyr OS build a915b2f12675 ***
hello from the BeagleY-AI MCU R5F: Zephyr 4.5.0-rc2 on beagley_ai
waiting for Linux (virtio status)
rpmsg-echo endpoint up, uptime 10 ms
```

Do not touch `remoteproc2` (`78400000.r5f`, the main-domain R5F) or the two C7x cores: TI's vision stack uses them and they are already attached.

## What does not work, or was not tried

- **One start per boot.** A second `echo start` after a stop fails: `module-reset deassert failed, ret = -19`, `Boot failed: -19` (`logs/restart-attempt.log`). The stop itself also logs `module-reset assert failed, ret = -19` while still returning 0. Reboot the board before the next load. **Cause: Unknown (suspected: the kernel's reset driver for this core).** Entry: [FAQ](../../portability/families/am67a/FAQ.md).
- **The image's own stock firmware name points at nothing.** The kernel looks for `j722s-mcu-r5f0_0-fw` at boot and logs `Direct firmware load ... failed with error -2`; the file does not exist on this image. Write it back after your run so the attribute is as you found it. **Cause: Third-party behavior.**
- **Stock `hello_world` was built but not loaded.** The one start per boot went to the echo image, whose banner is the hello line. A stock build would need the same cache flush to show its output.
- **UART1 (header pins 8 and 10) was not wired**; the console is the trace buffer only. No serial adapter was attached.
- **No latency under heavier load, no throughput test, no larger payloads than 256 B, no kernel-side measurement.**
- **Interrupt latency and tick accuracy on the R5F were not measured.**
- The main-domain R5F (`main_r5f0_0`) was not built or run.

## Errors met and fixes

Each row has a question-form entry with the exact text in the [AM67A family FAQ](../../portability/families/am67a/FAQ.md). Causes marked "suspected" were not confirmed, and the dumps behind them were not saved in `logs/`.

| You see | Cause (tag) | Fix |
|---|---|---|
| `west build` for the echo app: `'KERNEL_VERSION_STRING' undeclared` | The macro lives in `zephyr/version.h` (Our mistake) | `#include <zephyr/version.h>` (done) |
| CMake cannot find OpenAMP or libmetal | The workspace from `setup.sh` leaves those two modules out (Our mistake) | `west update open-amp libmetal` |
| `echo start` fails with `No such device`, `Boot failed: -19` | The core was started and stopped once in this boot; the cause is not found (Unknown, suspected: the kernel's reset driver for this core) | Reboot the board |
| Kernel log at boot: `Direct firmware load ... j722s-mcu-r5f0_0-fw failed with error -2` | The image's stock firmware file is not on the board (Third-party behavior) | Nothing; write the name back after your run |
| Linux sees no `rpmsg-echo` channel | Core not running, or the resource table has no vdev (`CONFIG_OPENAMP_RSC_TABLE_NUM_RPMSG_BUFF` is 0 by default) (Tool or docs) | The app's `prj.conf` sets 32 |
| The tick never fires (earlier image: output stops after `t=0`) | Suspected: `ti_dmtimer` writes `TCLR` back to back and the write-posted timer drops the compare-enable bit; the register dumps were not saved (Unknown, suspected: Third-party behavior) | `timer_fix()` in `app/src/main.c` |
| Mailbox reads stale | Suspected: the page `29010000` is cacheable under the R5F's default MPU map; whether Zephyr's table or the Cortex-R5 default sets it is not confirmed, and the diagnosis was not saved (Unknown, suspected: Third-party behavior) | Device-memory region 11 for that page (in the app) |
| `echo stop` hangs: `Device or resource busy`, `k3_r5_rproc_stop: timeout waiting for rproc completion event` | The image did not answer the kernel's `RP_MBOX_SHUTDOWN` (0xFFFFFF14) with `0xFFFFFF15` (Tool or docs: the protocol is not in the Zephyr board docs) | Reply on the mailbox and wait in WFI; the stop then returns in 31 ms with this image (0.029 s with the earlier three-ways image, `beagley-ai/bench/portability/r5f-app-2026-11-04.log`) ([FAQ](../../portability/families/am67a/FAQ.md)) |

## Streaming (2026-12-21)

Expected before the run: 8,000 to 25,000 echoes/s at 16 B, falling to 4,000 to 10,000 at 496 B; no loss at 16 B; a 30 percent chance that large sizes stall the writer with EAGAIN; under 10 percent change at real-time priority.

How: `linux/stream-run.sh` loads the same echo image once, binds rpmsg_char and runs `linux/stream.c` three times. Each run sends 20,000 messages back to back per size while a reader thread counts the echoes, so each count is two messages crossing. The MCU R5F only exists with the overlay `k3-am67a-beagley-ai-unused-off-wifi-on.dtbo` left out of `name_overlays` in the card's `uEnv.txt`. It was left out for this one boot, and the file was put back afterward (backup `uEnv.txt.bak-2026-12-21`). Log: `logs/stream-2026-12-21.log`.

| Size | Echoes/s, median of 3 (runs) | kB/s, median | Expected |
|---|---|---|---|
| 16 B | 6,746 (6,746, 6,905, 1,845) | 108 | 8,000 to 25,000: wrong, below |
| 64 B | 2,791 (2,791, 6,443, 1,852) | 179 | 8,000 to 20,000: wrong, below |
| 256 B | 5,383 (1,832, 5,384, 5,383) | 1,378 | 6,000 to 14,000: wrong, below |
| 496 B | 4,539 (4,537, 4,540, 4,539) | 2,251 | 4,000 to 10,000: inside |

All 320,000 echoes came back and none was lost. There are two modes. A run where `write()` hits EAGAIN (the ring is full) goes fast. A run with no EAGAIN settles near 1,840 echoes/s, about 0.54 ms each, whatever the size. Which mode a run gets changes from run to run, and the cause was not found. A run at `chrt -f 50` showed the same two modes. The firmware's trace counted 320,000 echoes with 0 errors.
