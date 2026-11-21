<!-- experiment
id: E355
board: BeagleY-AI
date: 2026-11-14
status: works
reached: verified
line: On the 7-zip 16.02 benchmark the BeagleY-AI scores 3,459 with four cores and 1,068 with one, against 5,783 and 1,769 on a Raspberry Pi 4 and 11,842 and 3,305 on a Raspberry Pi 5; its clock stayed at 1.4 GHz and nothing throttled
stop: none
-->
# How does the BeagleY-AI's CPU compare with a Raspberry Pi 4 and a Raspberry Pi 5 on the benchmarks the Pi community uses?

**Short answer.** About 60 percent of a Pi 4 and 29 to 32 percent of a Pi 5 on 7-zip (3,459 MIPS on four cores, 1,068 on one, 7-zip 16.02, sbc-bench 0.9.72). Memory copy is 1.7 GB/s against 2.3 and 6.0. AES-256-CBC through OpenSSL is 645 MB/s, 18 times the Pi 4 (36 MB/s, no AES instructions) and half the Pi 5 (1,368 MB/s). The four A53 cores held 1.4 GHz in every run; the board idles at 76 degrees C with no fan and never reached the 125 degrees C critical trip.

Terms: [vocab](../vocab.md). 1 KB = 1,024 bytes; OpenSSL's `k` and the MB/s figures use decimal units (1 MB = 10^6 bytes). Folder with scripts, logs and the table: [beagley-ai/sbc-bench](../../beagley-ai/sbc-bench/README.md).

## 1. Question

How fast are the BeagleY-AI's four Cortex-A53 cores on sbc-bench, 7-zip, OpenSSL, memory bandwidth and a compile, next to published Raspberry Pi 4 Model B and Raspberry Pi 5 results from the same tools?

## 2. Vendor position

The BeagleY-AI board page (https://www.beagleboard.org/boards/beagley-ai, read 2026-11-14) gives no 7-zip, OpenSSL or memory-bandwidth figures. The Pi numbers here come from sbc-bench's results list (`github.com/ThomasKaiser/sbc-bench`, `Results.md`, commit `21eac6f`; result files 3OBF for the Pi 4 and 8-NK for the Pi 5), where the Pi 4 ran at 1.8 GHz and the Pi 5 at 2.4 GHz.

## 3. What was tried

Board: BeagleY-AI 4 GB, BeagleBoard Edge AI image 11.00.00.08 (Arago, Linux 6.12.33), reached over Ethernet SSH. Every step ran under the board's shared lock, after the 1-minute load average fell under 0.3, with load and three SoC temperatures logged before and after (`guard.sh`, `step.sh`).

| Step | Tool and version | Where it ran |
|---|---|---|
| sbc-bench | 0.9.72, commit 21eac6f, `-c`, unattended | `debian:bookworm-slim` container (the image is not Debian; sbc-bench wants Debian or Ubuntu), `--privileged`, the board's own kernel |
| 7-zip 16.02 | p7zip 16.02 source from Debian's pool, built with gcc 12.2, `7za b` | same container |
| OpenSSL | 3.2.4 on the host, `openssl speed -evp aes-256-gcm sha256`, 1 and 4 processes, three runs each, and again with `OPENSSL_armcap=0` | host |
| STREAM | commit 6703f75, 20 M doubles per array, `-O3 -fopenmp`, 1 and 4 threads, three runs each | container (host has no libgomp) |
| Compile | Lua 5.4.7, `make linux -j1` and `-j4`, three runs each, gcc 13.3 | host |

All scripts, raw logs and `run_all.sh` (the same set, for the AM62L EVM later) are in `beagley-ai/sbc-bench/`. Rows are in `data/results/beagley-ai.csv` (`sevenzip_mips`, `mem_bandwidth`, `openssl_speed_mbps`, `compile_time_s`).

## 4. How far it got

Everything ran to the end except the first attempts at three steps, each fixed once:

| What went wrong | Cause | Fix |
|---|---|---|
| sbc-bench reports 7-zip 26.02 | Debian's `p7zip-full` 16.02+really26.02 is 7-Zip 26.02; the Pi results used 16.02 | Built 7-zip 16.02 from source (`make 7z` needs the RAR codec directory Debian strips; `make 7za` does not) |
| STREAM did not compile on the host | no `libgomp.spec` on the image | Built and ran it in the container |
| AES-256-GCM missing from the first OpenSSL pass | the log filter matched lower case only; OpenSSL prints `AES-256-GCM` | Case-insensitive filter, whole step repeated |
| busybox build too long | one single-thread build passed 375 s with about half its 800 objects done | Stopped it; used Lua 5.4.7 (about 1 minute) |

## 5. The line

Results (full table with sources in the folder README):

| Test | BeagleY-AI | Pi 4 B | Pi 5 |
|---|---|---|---|
| 7-zip 16.02, 4 threads, MIPS | 3,459 | 5,783 | 11,842 |
| 7-zip 16.02, 1 thread, MIPS | 1,068 | 1,769 | 3,305 |
| memcpy / memset, MB/s | 1,702 / 7,232 | 2,330 / 3,120 | 6,025 / 9,985 |
| OpenSSL AES-256-CBC 16 KB, MB/s | 645 | 36 | 1,368 |
| cpuminer, kH/s | 5.14 | 8.74 | 15.42 |
| Clock, MHz | 1,398 | 1,800 | 2,400 |

On its own: STREAM triad 2,146 MB/s on one thread and 5,296 on four; AES-256-GCM 540 MB/s and SHA-256 563 MB/s on one core with the Arm crypto instructions, 27.8 and 89.7 without them (19 times and 6 times); Lua 5.4.7 builds in 63.8 s with `-j1` and 29.3 s with `-j4`.

Per MHz the A53 does 0.76 single-thread 7-zip MIPS, the Pi 4's A72 0.98 and the Pi 5's A76 1.38. The gap to the Pi 4 is mostly clock (1.4 against 1.8 GHz) plus core width; the gap to the Pi 5 is both of those and memory (a quarter of its copy speed).

Clock and heat: the board has no cpufreq driver; sbc-bench measured 1,398 MHz before the runs and 1,382 to 1,397 MHz inside them. The thermal zone has no passive trip and no CPU cooling device, only fan trips (40, 48, 60 degrees C, no fan fitted) and a 125 degrees C critical trip; temperature was 75.3 to 80.6 degrees C across 3.5 hours of runs, 76 to 77 before each. Nothing throttled.

Where it is not like for like: sbc-bench versions differ (0.9.72 here, 0.9.2 for the Pi 4 result, 0.9.68 for the Pi 5), the Pi 4 result's memory test is older, the OpenSSL versions differ (3.0.22 here, 1.1.1k and 3.0.15 there), and each Pi number is one published run. Other services on the board added 6 percent average CPU use during the sbc-bench run (its own warning). No STREAM, AES-GCM, SHA-256 or compile-time results for the Pi 4 or Pi 5 from the same tools were found, so those rows have no Pi column.

## 6. Next moves

- Run `run_all.sh` on the AM62L EVM (2 x A53 at 1.25 GHz) for the same table; the board is off for now.
- Repeat the compile on a larger project (a kernel module set, SQLite with its tests) for a better multi-core scaling figure than Lua's 2.2 times.
- Add the Pi 4 and Pi 5 to the same table on the same day with the same sbc-bench version to remove the version differences.
- Run the 7-zip and OpenSSL steps on a board with the C7x busy to see whether the A53s slow down under accelerator load.

## 7. Limits

One BeagleY-AI, one day, on a board shared with other jobs. The Pi figures are other people's single runs. Lua is a small build. CPU benchmarks say nothing about the C7x deep-learning cores, the video codec or the camera path, which are what the board is for.
