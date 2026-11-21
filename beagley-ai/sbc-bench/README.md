# BeagleY-AI on the Raspberry Pi benchmarks

The BeagleY-AI (TI AM67A, 4 x Cortex-A53 at 1.4 GHz) reaches 3,459 on the 7-zip benchmark with all four cores, against 5,783 for a Raspberry Pi 4 (1.8 GHz) and 11,842 for a Raspberry Pi 5 (2.4 GHz): 60 and 29 percent. On one core it is 1,068 against 1,769 and 3,305. Memory copy is 1.7 GB/s against 2.3 GB/s (Pi 4) and 6.0 GB/s (Pi 5). Its A53 cores have the AES and SHA instructions that the Pi 4's A72 cores lack, so AES-256-CBC runs at 645 MB/s against 36 MB/s on the Pi 4 (the Pi 5 does 1,368 MB/s). The clock stayed at 1.4 GHz in every run and nothing throttled; the board idles at 76 degrees C with no fan.

Terms: [vocab](../../docs/vocab.md). 1 KB = 1,024 bytes; OpenSSL's `k` and sbc-bench's MB/s use decimal units (1 MB = 10^6 bytes). Written 2026-11-14. Run page: [docs/experiments/2026-11-14-beagley-ai-sbc-bench.md](../../docs/experiments/2026-11-14-beagley-ai-sbc-bench.md). Rows: `data/results/beagley-ai.csv` (tests `sevenzip_mips`, `mem_bandwidth`, `openssl_speed_mbps`, `compile_time_s`).

## Table

All BeagleY-AI numbers are from this folder's `logs/`. Pi numbers are from the sbc-bench results list (`github.com/ThomasKaiser/sbc-bench`, `Results.md`, commit `21eac6f`), result files linked in the last column. Medians of 3 where the tool repeats; sbc-bench's own memory and OpenSSL steps run once (OpenSSL twice).

| Test | BeagleY-AI | Pi 4 B | Pi 5 | Source of the Pi numbers | Conditions |
|---|---|---|---|---|---|
| 7-zip 16.02, 4 threads, total MIPS (median of 3 runs) | 3,459 (3,411 / 3,459 / 3,469) | 5,783 (5,783 / 5,815 / 5,769) | 11,842 (11,783 / 11,866 / 11,842) | [3OBF](https://github.com/ThomasKaiser/sbc-bench/blob/master/results/3OBF.txt), [8-NK](https://github.com/ThomasKaiser/sbc-bench/blob/master/results/8-NK.txt) | Same 7-zip version as the Pi list; built here from the Debian 16.02 source, `-O2`, gcc 12.2 |
| 7-zip 16.02, 1 thread, total MIPS | 1,068 | 1,769 | 3,305 | same | pinned to cpu0, one run each |
| 7-zip 26.02, 4 threads (sbc-bench's default here) | 3,684 (3,678 / 3,684 / 3,690) | | | | not comparable with the Pi list |
| 7-zip 26.02, 1 thread | 1,159 | | | | same |
| Clock during the runs (MHz) | 1,398 measured, fixed | 1,800 | 2,400 | same | BeagleY-AI has no cpufreq; sbc-bench measured it with `mhz` |
| memcpy, MB/s | 1,702 | 2,330 | 6,025 | same | sbc-bench's tinymembench, libc memcpy; Pi 4 value from the list's table (older sbc-bench 0.9.2) |
| memset, MB/s | 7,232 | 3,120 | 9,985 | same | same |
| STREAM triad, 1 thread, MB/s | 2,146 | not found | not found | | 20 M doubles per array, gcc 12.2 `-O3 -fopenmp`, median of 3 |
| STREAM triad, 4 threads, MB/s | 5,296 | not found | not found | | same |
| OpenSSL AES-256-CBC, 16 KB, MB/s | 645 | 36 | 1,368 | same | sbc-bench, OpenSSL 3.0.22 here; 1.1.1k (Pi 4) and 3.0.15 (Pi 5) there. The Pi 4's cores have no AES instructions |
| OpenSSL AES-256-GCM, 8 KB, 1 process, MB/s | 540.5 | not found | not found | | host OpenSSL 3.2.4, `openssl speed -evp`, median of 3 |
| OpenSSL SHA-256, 8 KB, 1 process, MB/s | 563.4 | not found | not found | | same |
| OpenSSL, crypto instructions switched off (`OPENSSL_armcap=0`), AES-256-GCM / SHA-256, 8 KB, MB/s | 27.8 / 89.7 | | | | same; shows what the A53's AES and SHA instructions are worth (19x and 6x) |
| cpuminer total, kH/s | 5.14 | 8.74 | 15.42 | same | sbc-bench `-c`, 5 minutes |
| Build Lua 5.4.7, `make -j1`, seconds | 63.84 | not found | not found | | gcc 13.3 on the board, median of 3 |
| Build Lua 5.4.7, `make -j4`, seconds | 29.28 | not found | not found | | same; 2.2x faster, the link and `lua.c` are serial |

Clock-for-clock, 7-zip single-thread MIPS per MHz: BeagleY-AI 0.76 (16.02), Pi 4 0.98, Pi 5 1.38 (computed from the rows above).

## Not like for like

- **7-zip version.** The Pi results used 7-zip 16.02. A bookworm container's `p7zip-full` is 7-Zip 26.02 (package version `16.02+really26.02`), which sbc-bench used by default. The 16.02 rows come from a 16.02 build made for this comparison.
- **sbc-bench version.** BeagleY-AI 0.9.72; Pi 4 result 0.9.2 (2022-02-04, Raspberry Pi OS Bullseye arm64, kernel 5.10, OpenSSL 1.1.1k); Pi 5 result 0.9.68 (2025-01-09, Bookworm arm64, kernel 6.6, OpenSSL 3.0.15). The list's Pi 4 memory columns come from an older memory test, so treat the memcpy and memset rows as indications.
- **Clocks.** 1.4, 1.8 and 2.4 GHz are each board's stock clock. The list also holds overclocked Pi results; none are used here.
- **Userland.** All three ran 64-bit Debian (the BeagleY-AI in a bookworm container on the board's own Arago 6.12.33 kernel; sbc-bench needs Debian or Ubuntu). gcc is 12.2 in the container and 13.3 on the host.
- **Background load.** Other programs ran on the board's services between locks; sbc-bench flagged 6 percent average and 15 percent peak other activity. Its single-thread 7-zip clock probe read about 700 MHz for part of the run; the score (1,159 MIPS on 26.02) and the clock measured before and after (1,398 MHz) show the core was at full speed.
- **Each Pi row is one published run.** One run per board, no spread.
- **Not found.** No STREAM, AES-GCM, SHA-256 or compile-time result for the Pi 4 or Pi 5 on the same tool and version was found. The rows say so rather than use a different tool.

## Throttling and clocks

- No cpufreq driver: `/sys/devices/system/cpu/cpu0/cpufreq` does not exist. sbc-bench measured 1,398 MHz (1,399.5 / 1,397.3 / 1,397.3) before and 1,382 to 1,397 MHz inside the 7-zip runs.
- Thermal: no passive trip point and no CPU cooling device. The only trip points are 40, 48 and 60 degrees C for a PWM fan device (no fan is fitted) and 125 degrees C critical. SoC temperature was 75.3 to 80.6 degrees C across all runs (`logs/*.log`, `temps_mC`), 76 to 77 degrees C at idle before each run.
- sbc-bench could not read temperature or throttling counters from inside the container (its temperature columns are empty); the host readings are in the `[before ...]` and `[after ...]` lines.

## Method

- Each step takes the board's shared lock (`flock /run/frl-heavy.lock`, `step.sh`) and waits for the 1-minute load average to drop under 0.3 (`guard.sh`); load and the three SoC temperatures are logged before and after. Loads before the steps: 0.15 to 0.28.
- `sbcbench.sh`: sbc-bench 0.9.72 (commit 21eac6f, script SHA-256 `d09513a6...a4868`), `-c`, `MODE=unattended`, in a `debian:bookworm-slim` container (`Dockerfile`) started with `--privileged --pid=host --net=host`. Its upload to a public paste site is blocked by a `curl` wrapper in the image; the result log is kept in `logs/sbc-bench-full.log`.
- `sevenzip16.sh`: p7zip 16.02 source from Debian's pool (SHA-256 `50adee7a...b14`), `make 7za` with `-O2 -std=gnu++03 -fpermissive`, `7za b -mmt=4` three times and `taskset -c 0 7za b -mmt=1` once.
- `openssl.sh`: `openssl speed -elapsed -seconds 5 -multi N -evp aes-256-gcm sha256` for N = 1 and 4, three runs each, plus three runs with `OPENSSL_armcap=0`. The first pass grepped for the wrong case and lost the AES-GCM lines (`logs/openssl-firstpass-noaesgcm.log`, SHA-256 identical within 0.4 percent); the repeat is `logs/openssl.log`.
- `stream.sh`: STREAM (jeffhammond/STREAM commit 6703f75), 20 million doubles per array (480 MB, far over the 512 KB L2), `-O3 -fopenmp`, 20 iterations, 1 and 4 threads, three runs each, built and run in the container because the host image has no libgomp (`logs/stream-first-try-no-libgomp.log`).
- `compile.sh`: Lua 5.4.7 (tarball SHA-256 checked), `make linux`, tree re-extracted before each run, `-j1` and `-j4`, three runs each. A busybox 1.36.1 build was tried first and stopped after 375 s (408 objects, one single-thread run unfinished) to free the board (`logs/compile-busybox-stopped.log`); no result from it.
- `summarize.py` prints the medians from `logs/`.

## Run the same set on another board

`run_all.sh` runs the identical set on any Linux board with docker, gcc, curl and openssl: copy this folder and `third-party/sbc-bench/sbc-bench.sh` (into the same folder) to the board, then `OUT=/root/sbc-out ./run_all.sh`. It needs network access (apt and GitHub inside the container) and about 55 minutes with the board to itself. For the AM62L EVM (2 x Cortex-A53 at 1.25 GHz) it has not been run.

## Limits

- One board, one day, a shared board; the Pi results are other people's single runs.
- sbc-bench's memory, OpenSSL and clock figures are single runs (OpenSSL twice).
- 7-zip MIPS and Lua build time say little about the camera, model or video work the board is bought for; the C7x and the video codec are not exercised.
- Lua is a small project (34 files); the -j4 speedup would be larger on a bigger one.
