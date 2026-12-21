# Post-quantum key exchange and hardware AES: numbers, raw reports and run scripts

Terms: [docs/vocab.md](../../docs/vocab.md). 1 kB = 1,024 bytes. Raw reports: [EVIDENCE.md](EVIDENCE.md).

A post-quantum key exchange step takes from 11.6 ms on the LP-EM-CC2755P10 to 49.6 ms on the LP-EM-CC2340R5. The AES hardware on five boards encrypts 1 kB at 2.39 to 9.39 cycles per byte.

The key exchange is ML-KEM-768, the method NIST standardized to resist quantum computers. The step timed is encapsulation: one side makes a shared secret and wraps it for the other side to open. The AES test is AES-128 in ECB mode, which encrypts each 16-byte block on its own. The source, the build scripts and the raw reports are in this folder.

You can rebuild every image listed under "What you can do" with no board. You need a board and a debug probe only to run it. Two of the run scripts ran on a board on 2026-12-20, both on the LP-MSPM0G3519: `mspm0/run_pqc.py` and `mspm0/run_aes.py`. The others have not been run from this copy; each says so in its first lines.

## ML-KEM-768 key exchange

Cycles for one encapsulation, median of three loads of three calls each, code in flash, TI Arm Clang 5.1.1.LTS at -O3, mlkem-native 2.0.0 unmodified. Each run first passes NIST's known-answer tests, which compare the output with published correct answers (the `kat_` lines in the raw reports), then times the call with the chip's own cycle counter, so host load does not change the number.

| Board | Clock | Cycles | Time | Lowest and highest of the loads |
|---|--:|--:|--:|---|
| LP-EM-CC2755P10 | 96 MHz | 1,110,510 | 11.6 ms | 1,110,465 and 1,110,544 |
| LP-CC1354P10-1 | 48 MHz | 1,152,209 | 24.0 ms | 1,152,109 and 1,152,273 |
| LP-MSPM33C321A | 160 MHz | 1,478,913 | 9.2 ms | the three loads agree |
| LP-MSPM0G3519 | 80 MHz | 2,330,313 | 29.1 ms | not kept: stored value, no raw report here |
| LP-EM-CC2340R5 | 48 MHz | 2,379,250 | 49.6 ms | the three loads agree |

Cycles are the number to compare. Time depends on the clock each board ran at.

## Hardware AES

Cycles per byte for 1 kB of AES-128 in ECB mode, encrypt, TI Arm Clang 5.1.1.LTS at -O2, code in flash. The hardware path is TI's AESECB driver on the CC boards and DriverLib AESADV on the MSPM0 boards, one block at a time. Every call loads the key, so key setup is inside the number. The hardware output is checked against tiny-AES-c, a small open-source AES in C, and against the example in FIPS-197, the AES standard. The value is the median of three runs.

| Board | Clock | Cycles per byte | Cycles for 1 kB | The three runs |
|---|--:|--:|--:|---|
| LP-EM-CC2755P10 | 96 MHz | 2.39 | 2,445 | 2,460, 2,445, 2,428 |
| LP-EM-CC2340R5 | 48 MHz | 3.17 | 3,250 | 3,250, 3,250, 3,250 |
| LP-CC1354P10-1 | 48 MHz | 4.65 | 4,760 | 4,759, 4,760, 4,760 |
| LP-MSPM0G3519 | 80 MHz | 9.33 | 9,555 | 9,555 in each |
| LP-MSPM0G5187 | 80 MHz | 9.39 | 9,620 | 9,620 in each |

Three more rows have one run and are not in the table above: LP-MSPM33C321A 7.43 at 32 MHz, LP-AM13E230 11.77 at 200 MHz and LP-MSPM0G3507 17.01 at 80 MHz. The MSPM33 and AM13E230 images time AES-256, which does 14 rounds against 10, so their numbers do not compare with the AES-128 rows. No raw report is kept in this folder for those three. The AM13E230 image now builds here (`build_aes.sh am13e230`) and has a run script, `am13e230/run_aes.py`, written on 2026-12-20 and not run on a board.

## Limits to read before comparing

- **The MSPM33C321A ran at two clocks.** The AES row ran at 32 MHz from the internal oscillator, with 0 flash wait states and the code cache off. The key-exchange row ran at 160 MHz from the PLL, with 2 flash wait states and both caches on. Do not set its AES cycles per byte beside its key-exchange cycles, or beside another board's, as if the memory behaved the same.
- **Different clocks, different flash wait states.** The boards ran from 32 to 160 MHz. Cycles do not scale evenly with the clock when flash needs wait states.
- **Key setup is inside the hardware number.** A driver that keeps the key loaded between calls would be faster per block. The software rows in the raw reports show both ways (`key_setup_inside` and `key_setup_outside`).
- **One block at a time.** The MSPM0 rows hand the module one 16-byte block per call through the CPU. DMA or a larger mode (CBC, CTR, GCM) would change the number. The MSPM0G3519 and MSPM0G5187 have the same module and differ by 0.06 cycles per byte.
- **No spread column in the results table.** The stored rows keep the median only; the three runs are in the raw reports.
- **Different SDKs.** CC1354P10 uses the F2 SDK 8.33.00.16. The CC2340R5 and CC2755P10 use the F3 SDK 9.21.00.36. The MSPM0 boards use the MSPM0 SDK 2.11.00.07. The MSPM33C321A uses the MSPM33 SDK 1.04.00.00.

## What you can do

Build an image with no board. Run each command from the root of this repository. Tools are found the way `frl` finds them (TI's install folders, or `FRL_F3_SDK`, `FRL_MSPM0_SDK`, `FRL_MSPM33_SDK`, `FRL_SYSCONFIG`, `FRL_TICLANG`). Output goes to `./out`.

```bash
# key exchange; the first three images also time ML-DSA-44, a post-quantum signature
portability/pqc-aes/cc2755p10/build_pqc.sh -O3
portability/pqc-aes/mspm33c321a/build_pqc.sh O3 160
portability/boards/mspm0g3519/build_pqc.sh -O3                      # LP-MSPM0G3519
portability/pqc-join/boards/cc2340r5/build.sh kem -O3               # LP-EM-CC2340R5, key exchange only

# hardware AES against tiny-AES-c (fetches tiny-AES-c at a pinned commit; needs network and git)
portability/pqc-aes/build_aes.sh cc2755p10        # also cc2340r5, mspm0g3519, mspm0g5187, mspm33c321a
portability/pqc-aes/build_aes.sh am13e230 -O2     # AES-256; needs the AM13E2x SDK 26.01.00.03; output in ./out/am13e230/aes-O2
```

Run an image on a board you own. Plug in the board, find your probe's serial with `python3 tools/frl/frl.py detect`, back up the board with `frl` first (see docs/frl.md), and set `FRL_PROBE` to that serial. The scripts stop and say so when it is missing. Put your own firmware back afterwards with `frl`.

```bash
FRL_PROBE=<serial> portability/pqc-aes/cc2755p10/run_pqc.sh out/pqc-O3 out/run/cc2755p10-pqc
FRL_PROBE=<serial> portability/pqc-aes/mspm33c321a/run_pqc.sh out/pqc-O3-160 out/run/mspm33-pqc
FRL_PROBE=<serial> python3 portability/pqc-aes/mspm0/run_pqc.py out/speed-run/lp-mspm0g3519/pqc-m0p-O3 out/run/g3519-pqc
FRL_PROBE=<serial> portability/pqc-aes/common/run_uart.sh cc2340r5 out/kem-O3 out/run/cc2340r5-pqc
FRL_PROBE=<serial> portability/pqc-aes/common/run_uart.sh cc2755p10 out/aes-cc2755p10 out/run/cc2755p10-aes
FRL_PROBE=<serial> python3 portability/pqc-aes/mspm0/run_aes.py mspm0g3519 out/aes-mspm0g3519 out/run/g3519-aes
FRL_PROBE=<serial> portability/pqc-aes/mspm33c321a/run_aes.sh out/aes-mspm33c321a
FRL_PROBE=<serial> python3 portability/pqc-aes/am13e230/run_aes.py out/am13e230/aes-O2 out/run/am13e230-aes   # first run erases and writes main flash; not run on a board yet
```

Where to look for the result:

- The first five commands write one report file per run. Its name starts with the last argument of the command, and it looks like the blocks in [EVIDENCE.md](EVIDENCE.md). Compare the `R,pqc,mlkem768_encaps` or `R,aes,hw_ecb_enc_1k` line with the tables above.
- The MSPM33C321A AES command prints `hardware, 1 kB, key inside: ... cycles per byte`. Compare that with the stored 7.43 at 32 MHz.

The numbers come from the chip's cycle counter and repeat closely from load to load, so a value far outside the spread in the tables points at a different build, clock or SDK.

## What is here

| Path | What |
|---|---|
| `cc2755p10/` | Key-exchange source (`pqc_board.c`), SysConfig file, linker file, `build_pqc.sh`, `run_pqc.sh`, and `aes.syscfg` for the AES image |
| `mspm33c321a/` | Key-exchange source (`pqc_main.c`), AES source (`aes_main.c`, AES-256), the cycle counter header, `build_pqc.sh`, `run_pqc.sh`, `build_aes` support (`common.sh`), `run_aes.sh`, and `read_ram.py` (flashes an image and reads RAM symbols over the probe) |
| `cc/`, `cc2340r5/` | The CC AES source (TI AESECB and AESCBC drivers) and its test harness, with the CC2340R5's SysConfig file, linker file and `main()` |
| `am13e230/` | `run_aes.py`, the run script for the LP-AM13E230 AES-256 image (written 2026-12-20, not run on a board) |
| `mspm0/` | The MSPM0 AES source (DriverLib AESADV), its harness, the two boards' SysConfig files and `run_aes.py`; `run_pqc.py` runs the LP-MSPM0G3519 key-exchange image (it needs OpenOCD 0.12 as well as DSLite) |
| `common/` | The cycle counter header for the CC boards, `capture.py` (reads one report from a serial port) and `run_uart.sh` |
| `build_aes.sh`, `fetch_tiny_aes.sh` | One AES build for the five boards, and the pinned tiny-AES-c fetch |
| `EVIDENCE.md` | The raw reports |

The shared key-exchange code is `portability/pqc-join/core`, with `third-party/mlkem-native` and `third-party/mldsa-native` unmodified.

## What was checked

On a MacBook (Apple Silicon, macOS 26.5), with the MSPM0 SDK 2.11.00.07, the MSPM33 SDK 1.04.00.00, the F3 SDK 9.21.00.36, SysConfig 1.28.0 and TI Arm Clang 5.1.1.LTS, from this repository's `build_pqc.sh` and `build_aes.sh`:

The stored linker maps and build records are not in this copy.

| Image built here | Result, bytes | Against the stored build |
|---|---|---|
| CC2755P10 key exchange, -O3 | flash 247,822, RAM 89,436 | The stored linker map says 247,822 and 89,436: equal |
| MSPM33C321A key exchange, -O3, 160 MHz | flash 243,552, RAM 92,908 | The stored linker map says 243,552 and 92,908: equal |
| CC2340R5 key exchange, -O3 | flash 93,190, RAM 36,478 | The stored row records 22.5 kB of stack and 14.0 kB of static data: equal to the byte. No stored flash size |
| MSPM0G3519 key exchange, -O3 | flash 255,656, RAM 90,120 | No stored size to compare |
| CC2755P10 AES, -O2 | flash 58,984, RAM 20,669 | The stored build record says 58,984 and 20,669: equal |
| CC2340R5, MSPM0G3519, MSPM0G5187 and MSPM33C321A AES, -O2 | built and linked | No stored size to compare |
| AM13E230 AES-256, -O2 | flash 15,936, RAM 13,405 (logs/build-am13e230.txt, built 2026-12-20) | No stored image or size to compare |

Not rebuilt: the CC1354P10 images (the F2 SDK was not installed). The AES source and build for the CC1354P10 is not in this folder; its three raw reports are.

Run on the LP-MSPM0G3519 on 2026-12-20, three loads each: `mspm0/run_pqc.py` (ML-KEM-768 and ML-DSA-44 known answers pass; ML-KEM-768 keygen, encaps and decaps within 0.1 percent of the stored cycle counts; ML-DSA-44 about 1 percent above them, cause not found) and `mspm0/run_aes.py` (FIPS-197 and SP 800-38A checks pass; hardware AES-128 ECB at 9.33 cycles a byte and CBC at 9.35, the stored values). The G3519 builds were changed for that run: the SysConfig wait for the clock-good flags is turned off, the clock settings are the same.

Not run: every other `run_` script and `read_ram.py`. Until someone runs one of those on its board and gets the stored line, its row is a stored result, not one you have reproduced.
