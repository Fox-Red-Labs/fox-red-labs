<!-- experiment
id: E380
board: TMDS62LEVM (AM62L evaluation module)
date: 2026-12-21
status: line found
reached: run
line: The AM62L's security-block driver (dthev2) runs AES-CBC at 56 MB/s at 4 kB and AES-GCM at 82 MB/s at 8 kB, against 665 and 519 MB/s for the A53's Arm crypto instructions, with a fixed cost of about 50 us per request; its async SHA-256 test crashes the kernel at the second test. The hardware random source (optee-rng) reads 471 kB/s and fails 2, 1 and 0 of 1,000 FIPS 140-2 blocks.
stop: unknown
page: none
-->
# How fast is the AM62L's security block at AES, GCM and SHA-256 next to the A53's Arm crypto instructions, and how fast is its hardware random source?

**Question.** For AES-CBC, AES-GCM and SHA-256, how many MB/s does the TMDS62LEVM's security-block driver deliver through the kernel crypto API, compared with the Armv8 crypto-extension (CE) code on the Cortex-A53, and how fast and how clean is `/dev/hwrng`? Terms: [vocab](../vocab.md). FAQ: [AM62L crypto](../../am62l-evm/crypto/FAQ.md). Rates use 1 MB = 1,000,000 bytes and 1 kB = 1,000 bytes; block sizes use 1 kB = 1,024 bytes; cycles per byte are at 1,250 MHz.

**Vendor position.** The AM62L data sheet (SPRSPA1B) lists AES, SHA, PKA, RNG, SM3/SM4 and a TRNG. The TI Linux kernel in the SDK carries `CONFIG_CRYPTO_DEV_SA2UL=m` and `CONFIG_CRYPTO_DEV_TI_DTHEV2=m`; the image bound `dthev2`. No document read for this run gives a throughput for it.

**Expectation (written 2026-12-20, before any run).**

- CE: AES-128-CBC about 1.3 cycles/byte at 16 kB; GCM 1.5 to 2.5; SHA-256 2 to 3; two cores about 1.9 times for GCM and SHA.
- Security block, if it binds: slower than CE, about 50 to 250 MB/s at 16 kB; a fixed setup of 20 to 100 us per request; clearly slower at 1 kB; near zero CPU use. No `gcm(aes)` hardware driver, since SA2UL has none for plain GCM.
- `/dev/hwrng`: 10 to 500 kB/s, under 50 kB/s if it is mailbox-bound; FIPS block failures under 0.5 percent per test.

**What we tried.** 2026-12-21 on a TMDS62LEVM with the SD-card image, Linux 6.18.38-ti-kvm, both A53 cores at 1,250 MHz with the `performance` governor (`logs/cpu.txt`). Probe of the kernel config, `/proc/crypto`, the platform drivers and the hardware random source (`logs/probe.txt`). The kernel has no AF_ALG for ciphers, hashes or AEAD, so the planned AF_ALG runs were replaced by tcrypt, the kernel's own speed test: mode 500 (AES ciphers), mode 211 (AEAD, GCM) and mode 404 (async SHA-256), 1 s per size, 3 passes each with `dthev2` loaded, and 3 passes with `dthev2` removed by `rmmod` so the CE code answers. Parsed with `parse.py` into MB/s and cycles per byte at 1,250 MHz. OpenSSL 3.5.7 `speed -evp` at 16 kB and 4 kB, 5 s, 3 runs, one process and two (`logs/openssl.txt`). `/dev/hwrng`: `dd bs=4096 count=256`, a 30 s Python loop that runs the four FIPS 140-2 tests, and `rngtest -c 1000`, 3 runs (`logs/hwrng.txt`). Files: `am62l-evm/crypto/`; the data are rows `aes_hw_cpb`, `aes_sw_cpb`, `sha256_cpb` and `hwrng_kBps` in `data/results/am62l-evm.csv`.

**How far it got.** Run and measured; no behavior check beyond the tools' own (tcrypt does not verify output in speed mode). Three passes each, medians; the spread of the three passes is under 3 percent for every figure in the table.

Encrypt, one thread, MB/s (cycles per byte):

| Algorithm and size | `dthev2` | CE |
|---|---:|---:|
| AES-128-CBC, 1 kB | 19.1 (65.4) | 572.0 (2.19) |
| AES-128-CBC, 4 kB | 56.1 (22.3) | 664.5 (1.88) |
| AES-128-GCM, 1 kB | 17.0 (73.6) | 362.4 (3.45) |
| AES-128-GCM, 8 kB | 82.5 (15.2) | 519.1 (2.41) |
| SHA-256, 16 B blocks | 0.40 (3,128), one run | 23.5 (53.1) |
| SHA-256, 1 kB | crash | 399.0 (3.13) |
| SHA-256, 8 kB | crash | 560.0 (2.23) |

User space, OpenSSL at 16 kB, one core: AES-128-CBC 941.9 MB/s (1.33 c/B), AES-128-GCM 573.4 MB/s (2.18), SHA-256 527.4 MB/s (2.37); two processes 1,136.7 MB/s for GCM and 1,046.8 for SHA-256, 1.98 times one core for both. OpenSSL never reaches `dthev2` (no AF_ALG, no engine), so these are CE figures.

Requests per second give the fixed cost: `dthev2` CBC runs about 19,400 requests/s at 16 bytes, 18,700 at 1 kB and 13,700 at 4 kB, which is 52, 53 and 73 us per request; GCM 1 kB is 60 us; SHA-256 at 16 bytes is 24,979 ops/s, 40 us. At 8 kB GCM the time per request is about 100 us, so the throughput rises as the fixed part is spread over more bytes.

Random source: `/dev/hwrng` is `optee-rng` (the list also holds `tpm-rng-0`). `dd` of 1 MiB reads 471, 471 and 472 kB/s; the Python loop 239.7, 232.6 and 234.8 kB/s (it spends time on the tests). FIPS 140-2: `rngtest` failed 2, 1 and 0 of 1,000 blocks; the Python loop 2 of 2,877, 2 of 2,791 and 0 of 2,818 blocks. The kernel entropy counter read 256 before and after each run.

**Expectation against measured.**

- CE CBC about 1.3 c/B at 16 kB: held, 1.33 (941.9 MB/s).
- CE GCM 1.5 to 2.5 c/B: held, 2.18 at 16 kB (2.41 at 8 kB in tcrypt).
- CE SHA-256 2 to 3 c/B: held, 2.37 at 16 kB.
- Two cores about 1.9 times for GCM and SHA: held, 1.98 for both.
- Security block slower than CE: held at every size tcrypt reaches (56 against 665 MB/s for CBC at 4 kB).
- Security block 50 to 250 MB/s at 16 kB: not tested at 16 kB; GCM at 8 kB was 82 MB/s, inside the range, and CBC at 4 kB, 56 MB/s, was at its low edge.
- Fixed cost 20 to 100 us per request: held, about 50 us (40 to 73 us across sizes).
- Clearly slower at 1 kB: held, 19 against 572 MB/s.
- Near zero CPU during the transfer: not shown. tcrypt keeps a thread running in both cases: `/proc/stat` over a whole mode-500 pass reads 54.8 percent busy of two cores with `dthev2` and 51.3 percent with CE (`logs/tcrypt-dthev2-r1-500.txt`, `logs/tcrypt-ce-r1-500.txt`). An offload figure needs a test that sleeps while the block works; not done.
- No hardware `gcm(aes)`: missed. `gcm-aes-dthev2` exists.
- Driver name `sa2ul`: missed; the bound driver is `dthev2` at `40800000.crypto`.
- `/dev/hwrng` 10 to 500 kB/s: held, 471 kB/s near the top. Under 50 kB/s if mailbox-bound: missed, so it is not mailbox-bound at that scale (the driver is `optee-rng`, a call into the secure world).
- FIPS failures under 0.5 percent: held, 0.2, 0.1 and 0 percent by `rngtest`; 0.07, 0.07 and 0 percent by the Python loop.

**The line.** `modprobe tcrypt mode=404` with `dthev2` loaded crashes the kernel at the second test (64-byte blocks, four 16-byte updates). The first test ran: 24,979 ops/s. Then:

```
[  117.840560] Unable to handle kernel paging request at virtual address ffffd529c21931d0
[  117.980370] Internal error: Oops: 0000000096000046 [#1]  SMP
[  118.060606] CPU: 1 UID: 0 PID: 700 Comm: 40800000.crypto Not tainted 6.18.38-ti-kvm #1 PREEMPT
[  118.083093] pc : crypto_dequeue_request+0x30/0x48
[  118.087797] lr : crypto_pump_work+0xa4/0x1a4 [crypto_engine]
```

The oops is in the driver's engine worker thread; the `modprobe` process, waiting for completion, then took a second oops (`queued_spin_lock_slowpath`). The kernel stayed up and was rebooted over ssh. The crash was seen once, on a trial pass (`logs/tcrypt-dthev2-r1-404.txt`; the call trace of the second oops is in `logs/tcrypt-404-dthev2-calltrace.txt`). Mode 404 on `dthev2` was not rerun: it crashes the kernel and each repeat costs a reboot. The same mode on the CE code ran 3 of 3 passes with no oops. Cause: not found. It points at the driver's multi-update hash path, which is a guess, not tested. So no `dthev2` SHA-256 figure exists above 16-byte blocks, and that row is `failed`.

The other stop is the 16 kB size. tcrypt's largest block is 4 kB for ciphers and 8 kB for GCM and hashes, and this kernel has no AF_ALG for ciphers, hashes or AEAD (`CONFIG_CRYPTO_USER_API_SKCIPHER`, `_HASH` and `_AEAD` not set). The 16 kB row for `dthev2` is `not_supported`; setting the three options in a rebuilt kernel would allow it (not tried; it is the figure the question wanted most).

Run notes: `dthev2` mode-211 pass 3 was cut off by a reboot from another job on the bench, not by the driver, and was rerun alone; its 8 kB GCM figure is within 2 percent of passes 1 and 2. `rmmod dthev2` worked with the driver idle. CPU off-load, key isolation and the other `dthev2` modes (CTR, ECB, XTS) were not studied beyond their tcrypt rows.

**Limits.** One board, one kernel build, one run day. tcrypt measures the in-kernel API in a single thread with the driver's own queueing; it is not what a user-space program or a file system would see. The 16 kB `dthev2` figure, the SHA-256 figure above 16 bytes, CPU use during an offload and random bytes per second under load were not obtained. The FIPS tests are a screen, not a certification; three runs. SA2UL was never bound, so nothing here describes it. This page does not say why the block costs 50 us per request.

**Ask.** If you know why `dthev2` fails on a multi-update async SHA-256 request, or whether TI's kernel has a fix, say the commit. If you have measured `dthev2` through AF_ALG at 16 kB, say the kernel build.
