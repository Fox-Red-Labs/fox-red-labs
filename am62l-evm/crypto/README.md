# How fast is the TI TMDS62LEVM (AM62L) security block at AES, GCM and SHA-256 next to the A53's Arm crypto instructions, and how fast is its hardware random source?

The `dthev2` security-block driver is slower than the A53 for every size the kernel's own test reaches: AES-CBC at 4 kB is 56 MB/s against 665 MB/s on the A53's Arm crypto instructions, and the block costs about 50 us per request. Its random source, `/dev/hwrng` (the `optee-rng` driver), delivers 471 kB/s and passed the FIPS 140-2 tests with 2, 1 and 0 failed blocks in 1,000. Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md). 1 kB = 1,000 bytes for rates, 1,024 bytes for block sizes; cycles per byte are at 1,250 MHz. **CE** is the Armv8 crypto extension (AES, SHA and PMULL instructions in the Cortex-A53). **tcrypt** is the kernel's own speed test.

## The board

| Part | Fact | Read from |
|---|---|---|
| Board | TMDS62LEVM (AM62L), SD-card image, Linux 6.18.38-ti-kvm | `logs/tcrypt-404-dthev2-calltrace.txt` |
| CPU | two Cortex-A53, governor `performance`, 1,250 MHz, features `aes pmull sha1 sha2` | `logs/cpu.txt` |
| Security block | driver `dthev2` at `40800000.crypto`, module `CONFIG_CRYPTO_DEV_TI_DTHEV2=m`, priority 400 | `logs/probe.txt`, `logs/tcrypt-dthev2-r1-404.txt` |
| What `dthev2` offers | `cbc(aes)`, `ctr(aes)`, `ecb(aes)`, `xts(aes)`, `gcm(aes)`, `sha256` | `logs/probe.txt`, `logs/tcrypt-dthev2-r1-500.txt`, `logs/tcrypt-dthev2-r1-211.txt` |
| CE path | `cbc-aes-ce`, `ctr-aes-ce`, `gcm-aes-ce`, `sha256-lib`, priority 300 | `logs/probe.txt` |
| Random source | `optee-rng` current; `tpm-rng-0` also listed | `logs/probe.txt`, `logs/hwrng.txt` |
| Not on this image | AF_ALG for ciphers, hashes and AEAD (`CONFIG_CRYPTO_USER_API_SKCIPHER`, `_HASH`, `_AEAD` not set), `/dev/crypto`, an OpenSSL engine | `logs/probe.txt` |

## Ten-minute path

Bench steps need the board booted to Linux with `ssh root@<board>`.

1. On the board: `sh /root/probe.sh` (copy `probe.sh` first). You should see `gcm-aes-dthev2 prio=400` and `sha256-dthev2 prio=400` above the CE drivers.
2. On the board: `sh tc.sh 500 test` loads `tcrypt` with `mode=500` (AES speed). It always ends with `EAGAIN`; the numbers are in `dmesg`, which `tc.sh` writes to `/root/tc-test-500.txt`. Takes about 4 minutes.
3. On the Mac: `python3 parse.py` prints MB/s and cycles per byte per driver, size and direction.
4. For the CE side: `rmmod dthev2`, repeat step 2, `modprobe dthev2`.
5. Random source: `dd if=/dev/hwrng of=/dev/null bs=4096 count=256` prints about 471 kB/s; `cat /dev/hwrng | rngtest -c 1000` prints the FIPS 140-2 counts.

Do not run `tc.sh 404` with `dthev2` loaded: it crashes the kernel (see FAQ).

## One-command build

Nothing to build. `crypto_run.sh` runs the whole measurement from the Mac over ssh (`H=<board address> ./crypto_run.sh`); it reboots the board after a kernel oops and goes on. `crypto_run2.sh` is the resume after a power cycle: it skips the `dthev2` passes that already exist. One tcrypt pass takes 240 s (mode 500), 97 s (mode 211) or 22 to 31 s (mode 404).

## What was measured

Median of 3 passes unless the row says otherwise. Rows are in `data/results/am62l-evm.csv`.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| AES-128-CBC encrypt, `dthev2`, 1 kB | 19.1 MB/s, 65.4 c/B | tcrypt mode 500 | measured | `aes_hw_cpb`, `1kb-cbc-tcrypt-cbc-aes-dthev2` |
| AES-128-CBC encrypt, `dthev2`, 4 kB | 56.1 MB/s, 22.3 c/B | tcrypt mode 500, largest block | measured | `aes_hw_cpb`, `4kb-cbc-tcrypt-cbc-aes-dthev2` |
| AES-128-GCM encrypt, `dthev2`, 8 kB | 82.5 MB/s, 15.2 c/B | tcrypt mode 211, largest block | measured | `aes_hw_cpb`, `8kb-gcm-tcrypt-gcm-aes-dthev2` |
| AES-128-CBC encrypt, CE, 4 kB | 664.5 MB/s, 1.88 c/B | tcrypt mode 500, `dthev2` unloaded | measured | `aes_sw_cpb`, `4kb-cbc-tcrypt-cbc-aes-ce` |
| AES-128-GCM encrypt, CE, 8 kB | 519.1 MB/s, 2.41 c/B | tcrypt mode 211, `dthev2` unloaded | measured | `aes_sw_cpb`, `8kb-gcm-tcrypt-gcm-aes-ce` |
| AES-128-CBC, OpenSSL, 16 kB | 941.9 MB/s, 1.33 c/B | one core, user space | measured | `aes_sw_cpb`, `16kb-cbc-openssl-armv8ce-x3` |
| AES-128-GCM, OpenSSL, 16 kB | 573.4 MB/s, 2.18 c/B; two cores 1,136.7 MB/s | user space | measured | `aes_sw_cpb`, `16kb-gcm-openssl-armv8ce` |
| SHA-256, OpenSSL, 16 kB | 527.4 MB/s, 2.37 c/B; two cores 1,046.8 MB/s | user space | measured | `sha256_cpb`, `16kb-openssl-armv8ce` |
| SHA-256, CE, 8 kB | 560.0 MB/s, 2.23 c/B | tcrypt mode 404 | measured | `sha256_cpb`, `8kb-tcrypt-sha256-lib` |
| SHA-256, `dthev2`, 16-byte blocks | 24,979 ops/s, 0.40 MB/s, about 40 us per request | one run; the next test crashed | measured | `sha256_cpb`, `16b-tcrypt-sha256-dthev2` |
| SHA-256, `dthev2`, 64 bytes and up | kernel oops | tcrypt mode 404 | measured | `sha256_cpb`, `1kb-tcrypt-sha256-dthev2` (failed) |
| `/dev/hwrng` read rate | 471 kB/s (dd), 234.8 kB/s (Python loop with FIPS tests) | `optee-rng` | measured | `hwrng_kBps` |
| FIPS 140-2 failed blocks | 2, 1, 0 of 1,000 (rngtest); 2 of 2,877, 2 of 2,791, 0 of 2,818 (Python) | 20,000-bit blocks | measured | `logs/hwrng.txt` |

The 16 kB figures come from OpenSSL, which runs its own code in user space (CE) and never touches `dthev2`: this kernel has no AF_ALG for ciphers. tcrypt's largest block is 4 kB for ciphers and 8 kB for GCM and hashes, so no `dthev2` figure exists at 16 kB.

## If you see this

- `Unable to handle kernel paging request at virtual address ffffd529c21931d0` with `Comm: 40800000.crypto` right after `tcrypt: test 1 (64 byte blocks, 16 bytes per update, 4 updates)`: you ran `tcrypt mode=404` with `dthev2` loaded. Reboot; `rmmod dthev2` first if you need the SHA-256 CE numbers.
- `modprobe tcrypt` returns an error (`EAGAIN`) and the board seems to have done nothing: that is normal, the results are in `dmesg`.
- `ls: cannot access '/dev/crypto': No such file or directory`: this image has no `cryptodev`, and no AF_ALG for ciphers, hashes or AEAD, so a user-space program cannot reach `dthev2`. Full list in the [FAQ](FAQ.md).

## Where these facts come from

Checked 2026-12-21. TMDS62LEVM on the lab bench, Linux 6.18.38-ti-kvm, OpenSSL 3.5.7 (`logs/openssl.txt`), `rngtest` from the image, tcrypt from the kernel. Mac: `parse.py` turns the tcrypt logs into MB/s and cycles per byte at 1,250 MHz (`logs/cpu.txt`). Data: `data/results/am62l-evm.csv`, rows `aes_hw_cpb`, `aes_sw_cpb`, `sha256_cpb`, `hwrng_kBps`. Write-up: `docs/experiments/2026-12-21-am62l-crypto-trng.md`. Notes for an assistant: [AGENTS.md](AGENTS.md). Errors: [FAQ.md](FAQ.md). Board folder: `am62l-evm/README.md`.
