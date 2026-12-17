# Mbed TLS 3.6 on the LP-MSPM0L2228: SHA-256, AES-GCM and ECDSA P-256 in software

Mbed TLS 3.6.8, unmodified and trimmed to crypto only, runs on the LP-MSPM0L2228's 32 MHz Cortex-M0+. It takes 70.2 kB of flash (27 percent of 256 kB) and 14.7 kB of RAM in the smallest passing build tried (6 kB heap, 3.5 kB stack). All 23 checks pass in each of 3 runs. An ECDSA P-256 signature takes 664 ms and its verification 2.32 s, all in software. **Status: Works**, with one limit: the chip's AES hardware is not used.

| Measure (median of 3 runs) | Value |
|---|---|
| Flash at `-Os` | 70.2 kB (27.4 percent of 256 kB); `-O2` is 106.1 kB |
| RAM as built | 23.2 kB: 5.2 kB static, a 12 kB heap, a 6 kB stack |
| Used at peak | heap 3.4 kB (an ECDSA operation), stack 2.6 kB |
| SHA-256 of 1 kB | 6.11 ms (191 cycles a byte) |
| AES-128-GCM of 1 kB | 25.9 ms (810 cycles a byte) |
| ECDSA P-256 sign, verify | 664 ms, 2.32 s |
| One side of ECDHE (elliptic-curve Diffie-Hellman key exchange, one side's share) on P-256 | 1.09 s |
| Random numbers | from the chip's true random-number generator (TRNG), 277 SysTick ticks (about 9 us) a 32-bit word in all 3 runs |

1 kB = 1,024 bytes. The three runs agree within 0.4 percent. The board's clock runs 0.842 percent fast against the Mac (line fit through 34 counts over 332 s, `logs/run-clock.json`), so the times above are for a nominal 32 MHz and true times are 0.84 percent shorter. Full tables: [RESULTS.md](RESULTS.md). Terms: [vocab](../../docs/vocab.md), [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md).

## The timings beat the written expectation

`EXPECTATION.txt` was written before the first measurement. Flash landed inside its range. Every timing came in faster than the range's low end.

| Measure | Expected | Measured |
|---|---|---|
| Flash | 70 to 95 kB | 70.2 kB |
| SHA-256 of 1 kB | 8 to 16 ms (250 to 500 cycles a byte) | 6.11 ms (191 cycles a byte) |
| AES-128-GCM of 1 kB | 40 to 80 ms | 25.9 ms |
| ECDSA sign | 1.5 to 3.5 s | 664 ms |
| ECDSA verify | 3 to 6 s | 2.32 s |

The measured values are 1.3 times (SHA-256), 1.5 times (GCM), 1.3 times (verify) and 2.3 times (sign) faster than the low end of each range. The cause is not explained: no kept log isolates it. The 0.842 percent clock offset is far too small to account for it.

## What is here

| Part | File |
|---|---|
| Mbed TLS 3.6.8 source, files as shipped | `third-party/mbedtls/` |
| Trimmed configuration, selected with `-DMBEDTLS_CONFIG_FILE` | `board/frl_mbedtls_config.h` |
| UART with a receive ring, SysTick, stack painting, hard-fault report | `board/board.c`, `board/mbedtls.syscfg` |
| Entropy source: the TRNG as `mbedtls_hardware_poll` | `board/trng.c` |
| Command loop: self-tests, known-answer checks, timings | `board/main.c` |
| Build, test driver, row maker | `build.sh`, `host/mbedtls_host.py`, `host/three_runs.sh`, `host/rows.py` |
| Raw logs and tool versions | `logs/` |

Switched on: SHA-256, HMAC, HKDF (key derivation), AES (ECB, CTR), CCM, GCM, P-256 and Curve25519 (X25519 key exchange), ECDH, ECDSA, CTR_DRBG (a random generator seeded from the TRNG) and the library's self-tests. Off: TLS, X.509, PSA, RSA, SHA-512. The console is UART0 on PA10 and PA11 to the probe's first serial port (`/dev/cu.usbmodem<probe serial>1`) at 921,600 baud. The chip has no 32-bit by 64-bit multiply, so every big-number multiply step is a software routine.

## Ten-minute path

**Warning:** step 2 erases the chip's flash. The old program is lost unless you backed it up first: `python3 tools/frl/frl.py backup --board mspm0l2228 --probe <probe serial>`. Put it back with `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`.

You need the board and its USB cable, the MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0 and CCStudio 21.0.1 (for the DSLite flasher) under `/Applications/ti` (`logs/tool-versions.txt`; the versions were read on 2026-12-14, after the runs, and show what is installed; the host OS and probe firmware were not recorded), `python3` with the `cryptography` package for the Mac-side signature check, and your probe serial from `xdsdfu -e` in CCStudio. Run every command from the top of the repo clone.

1. Build. It prints `flash_used=71864` and `built .../mbedtls.out`.

```bash
ports/mbedtls-mspm0/build.sh
```

2. Flash, run all checks and timings once, and print the pass lines.

```bash
PROBE_SERIAL=<probe serial> python3 tools/frl/lock.py exec --serial <probe serial> -- python3 ports/mbedtls-mspm0/host/mbedtls_host.py run out-mbedtls/mbedtls.out ports/mbedtls-mspm0/logs/mine
```

You should see 23 `PASS` lines and `RESULT 23/23`. `host/three_runs.sh <image> <log prefix>` repeats it three times with a fresh flash each time. 

## What the checks cover

- The library's own self-tests for SHA-256, AES, GCM, CCM, big numbers, elliptic curves, CTR_DRBG and entropy give 101 "passed" lines and no "failed" line in each run.
- Three known-answer checks (output compared with a published test vector), one vector each: RFC 4231 test case 1 (HMAC-SHA-256), RFC 5869 test case 1 (HKDF) and RFC 7748 section 6.1 (X25519, both public values and both shared secrets).
- ECDSA signs and verifies, and a flipped hash bit is rejected. The Mac verifies the board's signature with the `cryptography` package, so that check does not rest on the board agreeing with itself.
- ECDH (the key exchange, run on both sides) on P-256 and a TRNG-seeded CTR_DRBG.
- 256 raw TRNG words: 4,003 to 4,113 ones in 8,192 bits over the 3 runs and no repeated word. A sanity look, not a certification of the TRNG.

## Limits

- Software only: the chip's AES engine is not used and it has no public-key engine. No TLS, X.509 or RSA.

## What this does not show

Power draw, other curves, behavior under load (the self-tests run once per start), and any timing with the AES engine. Mbed TLS ships hooks for hardware AES and GCM (`MBEDTLS_AES_ALT`, `MBEDTLS_GCM_ALT`).

## FAQ

### ECDSA, ECDH or the elliptic-curve self-test fail with `-16`. What now?

`-16` is the library's allocation error. Raise the heap: with a 4 kB heap and a 3.5 kB stack the run ends at `RESULT 18/22` (the Mac-side signature check is skipped when ECDSA fails, so it lists 22 checks) and four checks fail with `rc=-16`, although the peak counter reads 2.6 kB (`logs/ladder-heap4096-stack3584-stdout.txt`). A 6 kB heap passes 23 of 23 (`logs/ladder-heap6144-stdout.txt`). Build with `HEAP=6144 STACK=3584 ports/mbedtls-mspm0/build.sh`. The four failing checks are `self_ecp`, `check_ecdsa`, `check_ecdh` and `bench_ecdsa_verify`.

### Is `-O2` faster than `-Os`?

For GCM yes (20.3 ms against 25.9 ms), for elliptic curves no: sign takes 720 ms against 664 ms, and the image is 106.1 kB against 70.2 kB (`logs/O2-summary.json`, `logs/size-O2.txt`).

### `printf` prints no digits for `%u` or `%08x`.

TI's C library does that on this chip. Use `%d`, or `board/frl_io.c`, which has its own small `printf` (`portability/shim/stm32hal_on_mspm0/logs/mspm0l2228/lp-probe-run1.log`).

## Source and license

The library is Mbed TLS 3.6.8 (tag `mbedtls-3.6.8`, commit `82e69999f91126589a28b70dd75b69fbcabe2711`), licensed Apache-2.0 OR GPL-2.0-or-later (`third-party/mbedtls/LICENSE`, `third-party/mbedtls/FRL-README.md`). The upstream source sits in `third-party/mbedtls/`; no line of it is changed, and tests, programs, docs, the framework submodule and build files are dropped. Everything in `board/` and `host/` is written for this port and uses the library's configuration and entropy hooks; `board/frl_mbedtls_config.h` sets the library's own options. A product that ships this code distributes code under that license, and its maker reads the license terms.

Next: wire the chip's AES engine through `MBEDTLS_AES_ALT` and `MBEDTLS_GCM_ALT` and compare with the 25.9 ms software figure.
