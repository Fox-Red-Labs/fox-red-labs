# TMDS62LEVM (AM62L) crypto and hardware random number source: errors, causes and fixes

Problems and surprises from the crypto and random-number run of 2026-12-21 on a TMDS62LEVM with Linux 6.18.38-ti-kvm. Each answer starts with the fix and quotes the text. Cause tags: Setup or handling; Tool or docs; Third-party behavior (Linux, drivers); Chip limit; Unknown. Notes for an assistant: [AGENTS.md](AGENTS.md). Terms: [vocab](../../docs/vocab.md).

### The kernel printed `Unable to handle kernel paging request` while tcrypt ran the SHA-256 test with `dthev2` loaded. What now?

Reboot (the kernel survived the oops and the run script rebooted the board over ssh with `systemctl reboot`), and for SHA-256 numbers `rmmod dthev2` first so the CE code answers. The first oops, from the log `logs/tcrypt-dthev2-r1-404.txt`:

```
[  116.824398] tcrypt: testing speed of async sha256 (sha256-dthev2)
[  116.830638] tcrypt: test  0 (   16 byte blocks,   16 bytes per update,   1 updates):  24979 opers/sec,    399664 bytes/sec
[  117.840523] tcrypt: test  1 (   64 byte blocks,   16 bytes per update,   4 updates): 
[  117.840560] Unable to handle kernel paging request at virtual address ffffd529c21931d0
[  117.980370] Internal error: Oops: 0000000096000046 [#1]  SMP
[  118.060606] CPU: 1 UID: 0 PID: 700 Comm: 40800000.crypto Not tainted 6.18.38-ti-kvm #1 PREEMPT
[  118.083093] pc : crypto_dequeue_request+0x30/0x48
[  118.087797] lr : crypto_pump_work+0xa4/0x1a4 [crypto_engine]
[  118.170463]  crypto_dequeue_request+0x30/0x48 (P)
[  118.175161]  kthread_worker_fn+0xc4/0x180
[  118.196650] Internal error: Oops: 0000000096000047 [#2]  SMP
[  118.396262]  crypto_wait_req+0x2c/0x44 [tcrypt] (second oops, in modprobe)
```

The `modprobe tcrypt` process, waiting in `wait_for_completion`, then took a second oops in `queued_spin_lock_slowpath` (PID 1117, tainted `D`). Test 0 (16-byte blocks, one update) finished; test 1 (64-byte blocks, four 16-byte updates) crashed in the engine's worker thread. The call trace is in `logs/tcrypt-404-dthev2-calltrace.txt`. Not rerun on `dthev2`; the same test with the CE code passed 3 of 3. Suspected: a fault in the `dthev2` driver's multi-update hash path (it crashes when the crypto engine dequeues the next request); not tested, so the cause is unknown. (TI Linux kernel driver).

### Why does `modprobe tcrypt mode=500` print an error and leave nothing loaded?

It is normal: tcrypt always refuses to stay loaded (`EAGAIN`) and the results are in `dmesg`. `tc.sh` captures `dmesg` after the `modprobe`.

### Can I measure `dthev2` through OpenSSL or Python (AF_ALG)?

No, not on this image. The kernel config has `# CONFIG_CRYPTO_USER_API_HASH is not set`, `# CONFIG_CRYPTO_USER_API_SKCIPHER is not set` and `# CONFIG_CRYPTO_USER_API_AEAD is not set`; only `CONFIG_CRYPTO_USER_API=m` and `CONFIG_CRYPTO_USER_API_RNG=m` are modules, there is no `/dev/crypto` (`ls: cannot access '/dev/crypto': No such file or directory`), and `openssl engine -t` lists only the dynamic engine loader, unavailable. OpenSSL therefore measures its own Armv8 CE code in user space, not `dthev2`: its 16 kB figures are CE figures. To reach `dthev2` from user space, rebuild the kernel with the three options set; not tried. For now use tcrypt (kernel side), whose largest blocks are 4 kB (ciphers) and 8 kB (GCM, hashes). (kernel config).

### Does the TI security block offer GCM?

Yes, as `gcm-aes-dthev2` (priority 400), with `cbc`, `ctr`, `ecb`, `xts` and `sha256` (`logs/probe.txt`, `logs/tcrypt-dthev2-r1-211.txt`). At 8 kB it reaches 82.5 MB/s against 519 MB/s for the CE GCM code. (speed, not support).

### Is the `dthev2` figure the driver or the hardware?

Not separated. About 50 us per request (CBC 1 kB 53 us, 4 kB 73 us; SHA-256 16 B 40 us) is the whole path: request queue, engine thread, DMA setup and completion. This run did not break it into parts.

### The `rngtest` FIPS count is not zero. Is the random source bad?

No. A true source fails about 0.1 percent of 20,000-bit blocks per test by design; four tests give about 0.8 failures per 1,000 blocks. `/dev/hwrng` (`optee-rng`) failed 2, 1 and 0 of 1,000 in three `rngtest` runs, and 2 of 2,877, 2 of 2,791 and 0 of 2,818 in the Python loop (`logs/hwrng.txt`). Three runs, one board: not a certification.

### The kernel says it started the requests pump with realtime priority. Is that an error?

No: `dthev2 40800000.crypto: will run requests pump with realtime priority` is printed twice at boot (`logs/probe.txt`).
