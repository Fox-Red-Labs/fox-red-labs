# TMDS62LEVM crypto and random numbers: notes for an AI coding assistant

What the AM62L's security-block driver and its hardware random source do on Linux 6.18.38-ti-kvm. Each line comes from a run; the log is in backticks. Errors: [FAQ](FAQ.md). Board notes: [AM62L AGENTS.md](../AGENTS.md).

- The security block is the `dthev2` driver at `40800000.crypto`, a module (`CONFIG_CRYPTO_DEV_TI_DTHEV2=m`); the SA2UL driver is also a module (`CONFIG_CRYPTO_DEV_SA2UL=m`) but is not the one that bound. `logs/probe.txt`, `logs/tcrypt-dthev2-r1-404.txt`
- `dthev2` offers `cbc(aes)`, `ctr(aes)`, `ecb(aes)`, `xts(aes)`, `gcm(aes)` and `sha256`, all at priority 400, above the CE code at 300; by priority the kernel picks `dthev2` first for an in-kernel user. `logs/probe.txt`, `logs/tcrypt-dthev2-r1-500.txt`
- `dthev2` costs about 50 us per request: 16-byte blocks run 0.31 MB/s (about 19,400 requests/s), 1 kB 19.1 MB/s, 4 kB 56.1 MB/s (CBC encrypt, median of 3). It is slower than the CE code at every size tcrypt tests. `logs/tcrypt-dthev2-r1-500.txt`, `logs/tcrypt-ce-r1-500.txt`
- `dthev2` GCM reaches 82.5 MB/s at 8 kB; the CE GCM path reaches 519 MB/s. `logs/tcrypt-dthev2-r1-211.txt`, `logs/tcrypt-ce-r1-211.txt`
- Do not run `modprobe tcrypt mode=404` with `dthev2` loaded: the first test (16-byte blocks) gives 24,979 ops/s, the second (64-byte blocks, 16 bytes per update) oopses in `crypto_dequeue_request` on the `40800000.crypto` kthread. `logs/tcrypt-dthev2-r1-404.txt`, `logs/tcrypt-404-dthev2-calltrace.txt`
- The CE SHA-256 path is `sha256-lib` (priority 300); mode 404 on it ran 3 of 3 passes with no oops: 399 MB/s at 1 kB, 560 MB/s at 8 kB. `logs/tcrypt-ce-r1-404.txt`, `logs/tcrypt-ce-r2-404.txt`, `logs/tcrypt-ce-r3-404.txt`
- To measure the CE path through tcrypt, `rmmod dthev2` first (it unloads cleanly, `md5` and `crypto_engine` stay), then `modprobe dthev2` afterwards. `logs/run2.log`
- This kernel has no AF_ALG for ciphers, hashes or AEAD (only the RNG interface is a module), no `/dev/crypto` and no OpenSSL engine, so OpenSSL measures its own Armv8 CE code in user space and never `dthev2`. `logs/probe.txt`
- OpenSSL 3.5.7 on one A53 core at 16 kB: AES-128-CBC 941.9 MB/s (1.33 c/B), AES-128-GCM 573.4 MB/s (2.18 c/B), SHA-256 527.4 MB/s (2.37 c/B); two processes scale 1.98 times for both GCM and SHA-256. `logs/openssl.txt`
- tcrypt's largest block is 4 kB for ciphers and 8 kB for GCM and hashes, so quote the size in any figure taken from it. `logs/tcrypt-dthev2-r1-500.txt`, `logs/tcrypt-ce-r1-404.txt`
- tcrypt keeps one core busy in both cases: whole-run `/proc/stat` shows 54.8 percent busy of two cores with `dthev2` and 51.3 percent with CE in mode 500, so these runs do not show a CPU saving from the hardware. `logs/tcrypt-dthev2-r1-500.txt`, `logs/tcrypt-ce-r1-500.txt`
- `/dev/hwrng` is `optee-rng` (not a TIFS mailbox driver here); 1 MiB with `dd bs=4096` reads at 471, 471 and 472 kB/s. `logs/hwrng.txt`
- FIPS 140-2 on `/dev/hwrng`: `rngtest -c 1000` failed 2, 1 and 0 blocks; a 30 s Python loop failed 2 of 2,877, 2 of 2,791 and 0 of 2,818 blocks. The entropy counter read 256 before and after each run. `logs/hwrng.txt`
- A reboot from another job cut the third `dthev2` mode-211 pass; it was rerun alone and gave 8 kB GCM within 2 percent of passes 1 and 2 (not a driver fault). `logs/run.log`, `logs/run2.log`
