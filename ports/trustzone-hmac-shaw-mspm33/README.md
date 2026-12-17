# HMAC-SHA256 on the SHAW hash block, LP-MSPM33C321A

The secure image of the TrustZone port computes HMAC-SHA256 on the chip's SHAW hash block, polled with no DMA: 24 of 24 checks pass in each of 3 runs, and the host recomputes all 5 printed tags from the key (5 of 5). One call for a 1 kB message took `10,490` cycles on the block against 97,435 in a compact C SHA-256, 9.3 times fewer, at 32 MHz (conditions in the table). Status: **Works**, polled only, with the limits below.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md). **HMAC** is a keyed hash. **TrustZone** splits the chip into a secure and a non-secure side. **SHAW** is the chip's SHA-2 hash block. **NSC** is the flash window with the entry points a non-secure program may call. **Polled** means the core waits on a status bit instead of using DMA. **DWT** is the core's cycle counter. **NONMAIN** is the boot-configuration flash area. 1 kB = 1,024 B.

Checked 2026-12-14 on one LP-MSPM33C321A with MSPM33 SDK 1.04.00.00, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS and DSLite 21.0.0.4106 from UniFlash 9.6.0 (`logs/tool-versions.txt`, read after the runs). Host: Mac, macOS 26.5.1, pyserial 3.5 under `/usr/bin/python3`.

This is a copy of [`ports/trustzone-mspm33`](../trustzone-mspm33/README.md) with one change: `tz_hmac` runs on SHAW. The key, the 22 other checks, the address checks and the fault recovery are unchanged. The old port's README lists SHAW as unused, and its `EXPECTATION.txt` says "no hash block I know of"; the SHAW block works.

## Run it

Flashing erases the board's flash. Back it up first and restore it afterwards (see Board state).

1. Build: `SEC_STACK=4096 bash ports/trustzone-hmac-shaw-mspm33/build.sh`. You should see `built .../secure.out and .../ns.out` and a size line with `secure_flash_used=7056`. Set `SYSCONFIG_DIR` if SysConfig 1.28 is not under `$TI_ROOT`.
2. Flash and capture: `DSLITE=<DSLite from UniFlash 9.6.0> ports/trustzone-hmac-shaw-mspm33/host/flash_run.sh <probe serial> 1`. You should see `Program verification successful`, then 24 `CHK` lines and `SUMMARY checks=24 pass=24 fail=0`, then the host's `RUN OK`.

## What was measured

| What | Number | Conditions | Source |
|---|---|---|---|
| Checks passed | 24 of 24 in each of 3 runs | 23 earlier checks plus `hmac_hw_equals_sw_1024`; images flashed in runs 1 and 2, run 3 after a reset | `logs/run1.log` to `run3.log`, `logs/grade1.txt` to `grade3.txt` |
| Host recomputed tags | 5 of 5 per run | lengths 0, 15, 64, 200 and 1 kB; key from `host/keygen.py` | `logs/grade1.txt` |
| HMAC-SHA256 of 1 kB, SHAW | `10,490` cycles (328 us) | polled; `DL_SHAW_init` and key load counted; the core copies each 64-byte block to a stack buffer; one call timed with the DWT counter inside `tz_hmac_bench` (secure image), first of two timed calls in the run; 32 MHz, `-Os`, 1 kB ramp message | `logs/run1.log` check 06, `logs/clock.txt` |
| Same message, software | `97,435` cycles (3.0 ms) | compact C SHA-256 written for this port (`src/sha256.c`), same image, compiler and `-Os`, timed right after the hardware call, one call per run; not TI's crypto library, which the lab's bench measured at `119,157` cycles for a plain 1 kB hash (`mspm33c321a/bench/RESULTS-mspm33c321a.md`) | `logs/run1.log` check 06 |
| Secure image flash | 6.9 kB | `-Os`; includes the software code kept as the reference | `logs/size.txt` (3 builds, identical) |
| Non-secure image flash | 6.4 kB | `-Os` | `logs/size.txt` |
| Secure RAM | 4.1 kB | 4 kB stack (the earlier port used 2 kB) | `logs/size.txt` |

The cycle numbers repeat in all 3 runs; that shows the count repeats for this message, not what it is on another clock or message. Hardware time includes the core copying the key and message into the block. With DMA it is expected to be lower (the lab's plain-hash bench read `1,889` cycles per 1 kB with DMA); that was not measured for HMAC. The secure image is 1.7 kB larger than the software-only one (5.2 kB). Suspected cause: both paths are linked; a build without the software path was not made. This missed the expectation (smaller than 5.2 kB) in `EXPECTATION.txt`.

## How the calls are ordered

TI ships HMAC on SHAW as a DMA example (`crypto_sha_256_hmac`) and as a driver for PSA crypto (`source/third_party/tf-psa-crypto/drivers/mspm33/sha`); neither runs in a secure image or from polled code. The secure image calls the block with DriverLib in the driver's order:

1. Reset and power the block before every tag (`DL_SHAW_init`).
2. Set the length once before the data, unless the message is empty.
3. Send each full 64-byte block as interim data.
4. Send the remainder (0 to 63 bytes) as the last data.

Earlier orders gave wrong tags and timeouts (returns `-3` and `-4`, `src/secure_main.c`): a length signal sent twice, and a full 64-byte block sent as the last data. Those run outputs were not kept. The final order changed three things together, so which one mattered was not tested.

## What this does not show

Attacks tried from the non-secure program, by the lab's own code: 3 direct reads of the key, 6 calls with bad pointers or lengths, 1 branch to a non-gateway address (`logs/run1.log` checks 10 to 21 and the `ATTACK` line). All were refused and the key does not appear in the log (`logs/grade1.txt`). That is a test that the checks fire, not a proof that the split isolates the key.

Not tried: a debugger, any side channel (timing, power, cache), hostile non-secure code beyond these calls, a test of the hardware hash state, more than one chip. Non-secure access to the SHAW block or its leftover state was not tested; SHAW is on the default attribution, which the port did not change. The test key is public (`host/keygen.py`). The message is a fixed ramp.

Nothing was written to NONMAIN: the build script rejects any byte in the boot-configuration sections of the link maps (`build.sh`, last map check), and NONMAIN read back equal to the backup after the runs (`logs/verify-readback.txt`).

## Board state

Backup first (`logs/backup.txt`). After the runs, the backup was restored with the restore command in `mspm33c321a/AGENTS.md` (`logs/restore.txt`) and read back equal for main flash and NONMAIN (`logs/verify-readback.txt`), so the demo the board plays is back.

## FAQ

**The HMAC returns wrong tags or `-3` or `-4`.** Suspected cause: no `DL_SHAW_init` before the tag, a second length signal, or a full 64-byte block sent as the last data. Use the order above.

## Files

`src/` (secure and non-secure sources, SysConfig files), `host/` (`keygen.py`, `run.py` grader, `flash_run.sh`), `build.sh` (set `SEC_STACK=4096`; build only), `EXPECTATION.txt`, `PORT-ENTRY.json`, `RESULTS-ROWS.csv`, `BOARD-DOC-LINES.md`, `logs/`.

Next: point the secure side at DMA to see whether the `1,889`-cycle plain-hash figure carries over to HMAC.
