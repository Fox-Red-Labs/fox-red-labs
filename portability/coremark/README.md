# CoreMark on TI boards: iterations a second, per MHz, source, raw reports and scripts

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Raw reports: [EVIDENCE.md](EVIDENCE.md).

CoreMark at -O3 runs from 78 to 872 iterations a second on nine TI boards, and from 2.28 to 4.44 per megahertz, so the order by speed differs from the order per megahertz. The LP-AM13E230 is fastest at 872.4 a second (200 MHz, 4.36 per MHz). The LP-EM-CC2755P10 has the best per-MHz figure, 4.44 at 96 MHz. The two MSPM0G boards, the LP-MSPM0G3519 and LP-MSPM0G5187, are within 0.1 percent of each other at 182.7 and 182.8 a second (80 MHz, 2.28 per MHz). Three boards here have source, a build script, a run script and raw reports in this folder. The run script ran on five boards from this copy on 2026-12-20: the LP-MSPM33C321A, the LP-MSPM0G5187, the LP-EM-CC2755P10, the LP-EM-CC2340R5 and the LP-AM13E230. On the LP-MSPM0G3519 it has not, and it says so in its first lines.

CoreMark is a small standard benchmark (EEMBC): it runs list, matrix and state-machine code for a set number of iterations and reports iterations a second. "Per MHz" divides by the clock so boards at different clocks compare. A flash wait state is an extra clock the core waits for each flash read at high clocks. -O3 is the compiler's speed-first setting. The compiler is TI Arm Clang 5.1.1.LTS and every build is bare metal, with the program in flash.

## Results, -O3

| Board | Core | Clock | Flash wait states | Iterations a second | Per MHz | Runs | Timed seconds | Raw report here | Rerun from this copy |
|---|---|--:|---|--:|--:|--:|--:|---|---|
| LP-AM13E230 | Cortex-M33 | 200 MHz | 3 (from the row) | 872.43 | 4.362 | 3 | 10.3, computed from 9k iterations | No | Build: yes. Run: ran 2026-12-20, three runs, 872.43 each (writes flash) |
| LP-MSPM33C321A | Cortex-M33 | 160 MHz | 2 (from the row) | 544.05 | 3.400 | 3 | 16.5 | Yes, three runs | Build and run script here |
| LP-EM-CC2755P10 | Cortex-M33 | 96 MHz | 6 (flash wait-state register, behind a cache) | 426.31 | 4.440 | 3 | 11.7 | Yes, three boots | `cc2755p10/baremetal/run.sh O3`, or `run_coremark.py cc2755p10 O3` here (ran on 2026-12-20: three loads, 426.31 each; erases and writes flash) |
| LP-CC1354P10-1 | Cortex-M33 | 48 MHz | Not recorded | 199.92 | 4.17 | 3 | 10.004 | Yes, three runs | `cc1354p10/baremetal/run.sh O3` |
| LP-MSPM0G3507 | Cortex-M0+ | 80 MHz | Not recorded | 183.61 | 2.295 | 2 | Not recorded | No | Table row only |
| LP-MSPM0G5187 | Cortex-M0+ | 80 MHz | 2 (the `FLASHWAIT` field reads 2) | 182.79 | 2.285 | 3 | 16.4 | Yes, three runs | Build and run script here |
| LP-MSPM0G3519 | Cortex-M0+ | 80 MHz | 2 (the `FLASHWAIT` field reads 2) | 182.73 | 2.284 | 3 | 16.4 | Yes, three runs | Build and run script here |
| LP-EM-CC2340R5 | Cortex-M0+ | 48 MHz | 2 (flash wait-state register) | 111.09 | 2.314 | 1 | 18.0 | Yes, one run | `cc2340r5/baremetal/run.sh O3`, or `run_coremark.py cc2340r5 O3` here (written and run 2026-12-20; erases and writes flash) |
| LP-MSPM0L1306 | Cortex-M0+ | 32 MHz | 1, from the data sheet ([the board's FAQ](../../mspm0l1306/FAQ.md) says its `MCLKCFG` field misreports) | 78.27 | 2.446 | 1 | 12 | In the board's own folder | |

Per MHz is the score divided by the clock. Two more boards have rows but no score: the LP-MSPM0C1104 does not fit (the standard CoreMark data set needs 20.2 kB of flash and 2.5 kB of stack on a chip with 16 kB of flash and 1 kB of RAM, a linker result), and the IWRL6432BOOST is waiting for a Linux build host.

Where "Raw report here" says No, the value is a stored result with no read-out in this copy. The LP-MSPM0L1306 ships its own CoreMark folder, `mspm0l1306/bench/coremark`: this folder does not copy it. Its log prints 83 iterations a second where the row says 78.27; the row is iterations times clock over total cycles, and the log divides by a whole number of seconds (12). Both are in the board's page.

## CoreMark's own rules, checked on the raw reports

CoreMark's README asks for a run of at least 10 seconds and a validated result.

- **10 seconds or more.** Every report in EVIDENCE.md passes: 16.4 s (G3519, G5187), 16.5 s (MSPM33C321A), 11.7 s (CC2755P10), 18.0 s (CC2340R5), and 10.004 s on the CC1354P10, which clears the limit by 4 milliseconds. The scripts here pick the iteration count for that: 3k at 80 MHz, 9k at 160 MHz.
- **Valid.** The board's log says `Correct operation validated` on the G3519, G5187, CC2755P10, CC1354P10 and CC2340R5 reports. The three stored MSPM33C321A logs kept only the score and CRC lines, so that sentence is not in them: their three seed CRCs (0xe714, 0x1fd7, 0x8e3a) are the values CoreMark expects, and the final CRC 0x382f is the same on all three runs.
- The final CRC changes with the iteration count (0xcc42 at 3k, 0x382f at 9k, 0xbd59 at 5k, 0x4983 at 2k), so only equal iteration counts have equal final CRCs.

## What the scores can and cannot say

- **Compare per MHz, not per second.** The clocks run from 32 to 200 MHz. A flash wait state costs more as the clock rises, so per MHz is not constant for one chip either. The two MSPM0G boards share one core and one clock and land 0.03 percent apart; the CC2755P10 sits above the 3.85 per MHz its data sheet gives and the row calls that unexplained.
- **Cortex-M33 and Cortex-M0+ are different cores.** The M0+ builds set `HAS_FLOAT=0` (no floating point); the MSPM33C321A build leaves CoreMark's default of 1. The CC boards use their own makefile settings.
- **Spread.** Runs on one board repeat to the last digits in the reports kept here (the G5187 cycle counts differ by two in 1313009933), because the count is cycles on the chip with nothing else running. That says the run repeats; it does not say two boards of one type agree. The rows carry no spread column.
- **The three G3519 runs were loaded with OpenOCD and the G5187 runs with DSLite.** The scripts here keep that split.

## Build an image with no board

Run from the root of this repository. Tools are found the way `frl` finds them (TI's install folders, or `FRL_MSPM0_SDK`, `FRL_MSPM33_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG`). You need the MSPM0 SDK 2.11.00.07 or the MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0. The clock file is TI's own SysConfig example from your SDK. Output goes to `./out/coremark/<board>/build-<level>-<clock>/`.

```bash
portability/coremark/build_coremark.sh mspm0g5187          # or mspm0g3519, mspm33c321a; -O3 at the table's clock
portability/coremark/build_coremark.sh mspm0g5187 O3 O2 Os # other levels
CLK=32 portability/coremark/build_coremark.sh mspm0g5187   # the 32 MHz clock instead
portability/coremark/build_coremark.sh am13e230 O3         # needs the AM13E2x SDK 26.01.00.03; output in ./out/am13e230/coremark-O3
portability/coremark/build_coremark.sh cc2755p10 O3        # also cc2340r5: needs the F3 SDK 9.21.00.36; -O3 or -Oz
```

The CoreMark files are the unmodified EEMBC files in `third-party/coremark`. Check them with `cd third-party/coremark && shasum -c coremark-source.sha1`. Their license, EEMBC's acceptable use agreement, is [third-party/coremark/LICENSE.md](../../third-party/coremark/LICENSE.md) and `SOURCE.txt` there names the upstream commit. The port (timer and result block) is `mspm0l1306/bench/coremark/core_portme.*` and `main.c` for the Cortex-M0+ boards, and `mspm33c321a/` in this folder for the MSPM33C321A; they are this project's, and the port files change no CoreMark algorithm.

Sizes of the images built for this page (flash and RAM in bytes): G5187 24,832 and 6,412; G3519 24,984 and 6,484; MSPM33C321A 25,984 and 10,312. The G5187 flash image built with this script has the same bytes as the one built earlier for the stored runs (24.3 kB, equal SHA-1, compared after converting both `.out` files to raw binary). No earlier image of the G3519 or MSPM33C321A is kept, so those two builds are not compared with anything. The earlier G5187 build used SysConfig 1.26.3; 1.27.0 and 1.28.0 give the same bytes.

## Run an image on a board you own

The MSPM0 boards need OpenOCD (the script reads the result from RAM with it), and the G5187 and MSPM33C321A need DSLite, which comes with CCStudio or UniFlash. Plug in the board and find your probe's serial with `python3 tools/frl/frl.py detect`. The image replaces the program on the board, so back it up first: `python3 tools/frl/frl.py backup --board mspm0g5187 --probe <serial>` prints the backup folder ([docs/frl.md](../../docs/frl.md)). Then set `FRL_PROBE` to the serial. The script stops and says so when it is missing. It loads the image, waits up to 90 seconds for the program to finish, and prints one line per run. It writes each run's report to `out/run/<board>-coremark.run<k>.txt` (a different prefix is its third argument), and nothing else; the MSPM0 boards also leave `<prefix>.log.bin`. Put your own program back afterwards: `python3 tools/frl/frl.py restore "<backup folder>" --probe <serial>`.

```bash
FRL_PROBE=<serial> python3 portability/coremark/run_coremark.py mspm0g5187 out/coremark/mspm0g5187/build-O3-80
# R,coremark,mspm0g5187,build-O3-80,score=182.79,per_mhz=2.285,seconds=16.4,flashwait=2,valid=True,crcfinal=0xcc42   (the stored value, not a new run)
```

Run on five boards from this copy on 2026-12-20. The LP-MSPM33C321A at 160 MHz and -O3 gave 544.05 with a valid result in three runs, the table's value. The LP-MSPM0G5187 at 80 MHz and -O3 gave 182.79 in three runs (2.285 per MHz, valid, `crcfinal` 0xcc42, 16.4 s), the table's value. The board was backed up first and restored afterwards, with main flash and NONMAIN read back equal to the backup. A first attempt on that board printed no result line although the board had finished: the script read only one of OpenOCD's two output streams, and OpenOCD prints the memory words on the other. The script now reads both. The LP-EM-CC2755P10 at -O3 gave 426.31 in three loads, the LP-EM-CC2340R5 at -O3 gave 111.09 in three loads and the LP-AM13E230 at -O3 gave 872.43 in three runs, the table's values (details below). On the LP-MSPM0G3519 the script has not been run from this copy. The decoding was checked on the stored reports in EVIDENCE.md, and each of those gives the line the table shows. The stored runs repeat to within a few cycles in over a billion, so a run that disagrees noticeably with the table is worth checking: the image, the clock and the board.

Three boards have a run path that was written on 2026-12-20. All three ran that day. The LP-AM13E230 needs TI's OpenOCD, the AM13E2x SDK 26.01.00.03, SysConfig 1.28.0 and TI Arm Clang 5.1.1.LTS. The two CC boards need DSLite (it comes with CCStudio or UniFlash), the F3 SDK 9.21.00.36, SysConfig and TI Arm Clang 5.1.1.LTS, because their run builds the image again.

- **LP-AM13E230:** `FRL_PROBE=<serial> python3 portability/coremark/run_coremark.py am13e230 out/am13e230/coremark-O3 out/run/am13e230-coremark`. The first run erases and writes the main-flash sectors the image covers; later runs only reset the board and read the result from RAM. Each run waits 40 seconds. On 2026-12-20 three runs of the -O3 image each read 872.43 iterations a second (4.362 per MHz, valid, `crcfinal` 0x382f), equal to the table, in 132 seconds in all. The pre-flash check (`tools/preflight_image.py`) raised nothing on the image. The board was backed up first and restored afterwards, with the main-flash read-back equal to the backup. The log of these runs is not in EVIDENCE.md.
- **LP-EM-CC2755P10 and LP-EM-CC2340R5:** `FRL_PROBE=<serial> python3 portability/coremark/run_coremark.py cc2755p10 O3 out/run/cc2755p10-coremark`. The second argument is the level, not a folder. Each of three runs calls `<board>/baremetal/run.sh`, which builds the image again, erases the board's flash, writes the image, starts it and reads the report from the board's serial port. On the LP-EM-CC2755P10 on 2026-12-20 the three loads each read 426.31 iterations a second (4.441 per MHz, valid, `crcfinal` 0xbd59), equal to the table, in 78 seconds in all. The board was backed up first and restored afterwards with `frl restore`; the read-back matched except one settings sector that the restored program rewrites itself. On the LP-EM-CC2340R5 the same day the three loads each read 111.09 iterations a second (2.314 per MHz, valid, `crcfinal` 0x4983, 18.0 s), equal to the table. The board was backed up first and restored afterwards with `frl restore`; the boot configuration read back equal to the backup, and main flash matched except one settings sector that the restored program rewrites itself. The logs of those runs are not in EVIDENCE.md.

None of the three restores the board: back it up first and put your program back afterwards. `python3 portability/coremark/run_coremark.py --check` needs no board: it decodes the CC reports in EVIDENCE.md, and the AM13E230 logs when they are present. Those logs are not in this copy.

## Not covered

- **AM13E230 raw reports.** Its build and run scripts were written on 2026-12-20 and the port is `am13e230/bench/coremark`, but no raw report of this board is in EVIDENCE.md, and no stored image exists to compare the new build with. What the -O3 builds of 2026-12-20 printed is in `logs/build-<board>.txt` (AM13E230, CC2755P10, CC2340R5).
- **MSPM0G3507:** a row only (two runs, 183.61 and 183.67).
- **Different optimization levels** (-O2, -Os, -Oz) have stored runs for the G3519, G5187 and MSPM33C321A; the build script builds them, and this page shows -O3 only.
