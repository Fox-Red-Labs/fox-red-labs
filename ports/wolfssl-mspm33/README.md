# wolfCrypt on the LP-MSPM33C321A: test, benchmark and TRNG seed

wolfCrypt 5.9.4 (wolfSSL's crypto library), with no change to wolfSSL's source, passes its own test (`wolfcrypt_test`, 49 algorithm lines) and runs its own benchmark (`benchmark_test`) on the LP-MSPM33C321A. The chip's true random number generator (TRNG) seeds wolfSSL's SHA-256 random generator, and both programs print on the probe's serial port. **Status: Works**, in software only: no hardware AES or SHA block is used.

At 32 MHz the image needs 449.1 kB of flash (43.9 percent of the 1 MB), 2.1 kB of static RAM, 11.4 kB of heap and 3.5 kB of stack. SHA-256 runs at 405 KiB/s, AES-128-GCM at 306 KiB/s, ECDSA P-256 sign takes 77.7 ms and verify 122.9 ms (45.4 ms and 50.0 ms with wolfSSL's P-256 assembly), and Ed25519 sign takes 27.8 ms. All 49 test lines pass in 3 of 3 runs at 32 MHz and at 160 MHz. The benchmark finished clean in 3 of 3 runs at 32 MHz and in 2 of 3 at 160 MHz: run 3 at 160 MHz lost its TRNG seed in the last benchmark row (below). The 160 MHz speeds are from run 1; run 3 lost its seed only in the last row.

| What | 32 MHz, C | 160 MHz, C |
|---|---|---|
| `wolfcrypt_test` | 49 of 49, 3 of 3 runs | 49 of 49, 3 of 3 runs |
| Flash | 449.1 kB | 449.8 kB |
| SHA-256 | 405 KiB/s | 1,677 KiB/s |
| AES-128-GCM encrypt | 306 KiB/s | 1,079 KiB/s |
| ECDSA P-256 sign / verify | 77.7 ms / 122.9 ms | 22.0 ms / 35.9 ms |
| Ed25519 sign / verify | 27.8 ms / 63.2 ms | 8.4 ms / 19.5 ms |

Every measurement, with its log, is in [RESULTS.md](RESULTS.md). The three runs of a build agree within 0.2 percent, except Ed25519 verify at 160 MHz (19.4 to 19.9 ms, not explained). Cycles per byte are higher at 160 MHz than at 32 MHz for the same C code, because the flash needs 2 wait states at 160 MHz and none at 32 MHz.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md). Checked 2026-12-14 on one LP-MSPM33C321A with wolfSSL v5.9.4-stable (commit 3c5eead44904df64e6a5a1f4ebdce377d35a849a), MSPM33 SDK 1.04.00.00, TI Arm Clang 5.1.1.LTS and SysConfig 1.28.0 (the SDK's pin and clock set-up tool); DSLite (TI's command-line flash tool) 21.0.0.4166. Versions are in `logs/tool-versions.txt` (read after the runs). 1 kB is 2^10 bytes; KiB/s are 2^10 bytes a second.

## Source and license

wolfSSL is dual-licensed: the GNU General Public License version 3 (the source headers say "either version 3 of the License, or (at your option) any later version") or a commercial license from wolfSSL Inc. Source: `third-party/wolfssl/LICENSING` and `third-party/wolfssl/COPYING`, v5.9.4-stable.

Get the source once, before the first build: `third-party/wolfssl/fetch.sh` clones tag v5.9.4-stable into `third-party/wolfssl/upstream/` and checks out the pinned commit.

- The build uses wolfSSL's source unchanged (`third-party/wolfssl/PINNED.txt` holds the tag and commit). No file in this folder is upstream or copied from it; `board/main.c`, `board/user_settings.h`, `build.sh` and `host/` call wolfSSL's API and have no license header of their own.
- TI's DriverLib code linked into the image keeps its TI notice (`license_mspm33_sdk_1_04_00_00.txt` in the SDK).
- A product that ships this code to others must be released as a whole under GPL-3.0 or later with its complete source, or its maker must buy wolfSSL's commercial license.

The console is UART UC12, PA10 TX, probe serial port 1 (`/dev/cu.usbmodem<probe serial>1`), 115200 8N1. You need a Python with pyserial.

**Warning: step 4 erases the whole main flash (`-e`) and writes the image. The previous program is lost. Back it up in step 1 and restore it from that backup to get back.**

## Ten-minute path

1. Back up the flash and the boot configuration (commands in `mspm33c321a/AGENTS.md`; `python3 tools/frl/frl.py backup --board mspm33c321a --probe <probe serial>`). Never write NONMAIN; the build checks the map and refuses an image that places anything in `BCR_CONFIG` or `BSL_CONFIG`.
2. Fetch wolfSSL (`third-party/wolfssl/fetch.sh`), then build (about 25 s): `SYSCONFIG_DIR=<SysConfig 1.28 folder> ports/wolfssl-mspm33/build.sh`. You should see `flash_used=459888` and `built .../out/c-32/wolf.out`. Options: `MHZ=160`, `SP=asm` (wolfSSL's assembly P-256 code), `ARM=1` (wolfSSL's Thumb-2 assembly for AES, SHA, ChaCha, Curve25519; fails a test, below), `OPT=-Os`, `SOAK=330` (adds five minutes of clock stamps for the clock check).
3. Check the image: `python3 tools/preflight_image.py mspm33c321a ports/wolfssl-mspm33/out/c-32/wolf.out` prints `SAFE`.
4. Flash, reset and grade three times: `DSLITE=<DSLite binary> XDS110RESET=<xds110reset binary> PYTHON=<python> ports/wolfssl-mspm33/host/run_all.sh ports/wolfssl-mspm33/out/c-32/wolf.out <probe serial> c-32`. You should see `flashed` and three `RUN OK` lines. The flash step is DSLite with `-e -f -v`; `host/flash.sh` retries up to 4 times and checks for `Program verification successful` (`logs/c-32-flash.txt`).

## What is in the build

- `board/user_settings.h` sets wolfCrypt: SHA-2, SHA-3, AES (CBC, ECB, CTR, GCM, CCM), ChaCha20-Poly1305, HMAC, HKDF, CMAC, ECC P-256, Curve25519, Ed25519. RSA, DH, P-384, P-521 and TLS are not built.
- `board/main.c` holds console output, the benchmark clock (the chip's cycle counter, DWT), the TRNG seed and memory marks. wolfSSL allocates from the C library heap (`WOLFSSL_SMALL_STACK`), so static RAM is 2.1 kB.
- `board/wolfssl32.syscfg` and `board/wolfssl160.syscfg` set UART, TRNG, LED and clock; `host/` holds the flash, run and grading scripts.

## Random numbers

`frl_trng_seed()` in `board/main.c` starts the TRNG again for every seed request (power off and on, divider, `NORM_FUNC` command, decimation 4), drops the first word and clears the capture-ready flag before each read. The TRNG clock divider is 2 at 32 MHz and 8 at 160 MHz (`board/wolfssl160.syscfg`). At each boot the image reads 256 words and checks them as the STM32 layer in this repository does. In all 12 boots (four builds, three runs each), 4,012 to 4,194 of 8,192 bits were set, with no equal, repeated or shifted words (`FRL TRNG` line of each `logs/*-run*.txt`).

One run failed to seed. In `logs/c-160-run3.txt` the benchmark printed `FRL SEED error -1 after 4138 words` (the code's capture-ready timeout) and `InitRNG (SHA-256 init bench) failed -199`, then `Benchmark RNG SHA256 Init/Free 256 failed: -199`. The test lines passed and the grader printed `RUN OK` anyway (`logs/c-160-grade3.txt`), so read the log, not the verdict. The other 11 runs show no seed error. The cause is not explained, so the per-request restart is not shown to be a complete fix.

## FAQ

### The build with `ARM=1` stops at `GMAC     test failed!`. Can I use its speed?

No. The test stops at the GMAC test after 28 algorithms pass, so the later algorithms are untested. The image builds (439.6 kB) and prints SHA-256 at 675 KiB/s, ChaCha20-Poly1305 at 1,000 KiB/s and Ed25519 sign in 12.1 ms (`logs/asm-32-armasm-run1.txt`), but those numbers are not validated. Build without `ARM=1`.

### The benchmark prints `InitRNG (SHA-256 init bench) failed -199`. Is the TRNG broken?

Seen once in 12 runs, at 160 MHz (`logs/c-160-run3.txt`): the seed read timed out (`FRL SEED error -1`). Reset the board and run again; the earlier 11 runs and the 12 boot checks were clean. The cause is not known.

More lines for the board's own FAQ are in `BOARD-DOC-LINES.md`.

## Limits and what this does not show

- Software only: no hardware AES or SHA; P-384, P-521, RSA, DH and TLS are not built or tested. The only random source tested is the TRNG, and no statistical suite beyond the 256-word check was run.
- wolfSSL's benchmark prints ms and KiB/s from the nominal clock; the board's clock reads 0.59 percent fast at 32 MHz and 0.58 percent at 160 MHz against the Mac (`RESULTS.md`).
- One unit, one compiler (TI Arm Clang 5.1.1.LTS, -O2). `-Os` was not measured.
- The test aborts at its first failing algorithm; the board prints `FRL DONE` after the benchmark either way.
- No comparison with other Cortex-M33 chips or other wolfSSL ports is made.
- Hardware hash and AES blocks are not used. This repository measured SHAW (the chip's SHA hardware block) at 1.84 cycles a byte through DMA (`data/results/mspm33c321a.csv`, `sha256_cpb`, `hw-driver-shaw-dma-ticlang-o2`) against 77.1 here, and the AES engine's GCM at 25.09 cycles a byte (`aes_hw_cpb`, `1kb-gcm-ticlang-o2-keyin-st-layer-128bit`) against 102.2 here.

Expectation written first (`EXPECTATION.txt`): 250 to 400 kB of flash and SHA-256 near 1.0 MB/s. The image is 449.1 kB and SHA-256 is 0.40 MiB/s at 32 MHz.

Next: add one callback file for wolfSSL's crypto-callback interface (`WOLF_CRYPTO_CB`, `wolfssl/wolfcrypt/cryptocb.h`) that calls DriverLib for SHA-256 and AES, then rerun the three runs; and find why `c-160-run3` lost its seed. Upstream: nothing sent to wolfSSL.
