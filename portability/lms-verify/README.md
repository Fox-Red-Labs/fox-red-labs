# LMS signature check (RFC 8554) for firmware updates on the MSPM0G5187, in portable C

> **Not in this repository:** `bench/build.sh`, `bench/run.py`. The steps on this page that use them will not run from a clone.

A 2-file C checker says whether an image was signed by your key, using only SHA-256. It accepts signatures made by three other LMS programs and refuses every single-bit change tried. **Status: Works** in the LP-MSPM0G5187's UART bootloader and as a test program on the LP-AM243, one board each. On the LP-MSPM0G5187 a 5 kB program is checked in 104 to 133 ms, a 53 kB one in 250 to 270 ms.

Terms: [vocab](../../docs/vocab.md). Board FAQs: [LP-MSPM0G5187](../../mspm0g5187/FAQ.md), [LP-AM243](../../am243x/FAQ.md). **LMS** is a signature method built from hashes, described in RFC 8554 and named by the NSA's CNSA 2.0 for signing firmware. **HSS** stacks LMS trees; one level is enough here. A **leaf** is one signature a key can make. **W** trades signature size against time. A **chain step** is one SHA-256 hash inside one of the signature's hash chains; checking a signature walks every chain to its end. The **UART bootloader** is [this update bootloader](../../ports/uart-update-mspm0/README.md).

## What it costs

| LP-MSPM0G5187 bootloader, TI Arm Clang `-Os` | Plain (CRC-32) | Signed |
|---|--:|--:|
| Bootloader in flash | 7.2 kB of 8 kB | 9.7 kB of 12 kB |
| Largest program per slot (from the slot map, `common/uu.h`) | 58.0 kB | 53.5 kB |
| Signature, tree height 10, W=4 | none | 2.5 kB |
| Signature check, 5.0 kB program | none | 104 to 133 ms |
| Signature check, 53.0 kB program | none | 250 to 270 ms |
| Whole update, 52.9 kB program (signed: program plus signature) | 2.20 s | 2.57 to 2.59 s |

The core runs at 80 MHz. The largest programs sent were 52.9 kB (plain) and 53.0 kB (signed); the slot limits above were not sent. The check runs at the end of an update and again at every start, so it adds to each power-up. The time varies with the signature, likely because the hash chains differ in length (not tested).

1 kB is 1024 bytes. Sizes: `ports/uart-update-mspm0/logs/size.txt` and `logs/signed/size.txt`.

## Other cores

`bench/` checks four signatures and times them, with nothing written to flash on the LP-AM243 (Cortex-R5F at 800 MHz, `-O2`, best of 5 calls in each of 3 runs, `logs/am243x-O2/`):

| Message | W=4, 2.5 kB signature | W=8, 1.4 kB signature |
|---|--:|--:|
| 1 kB | 3.39 ms | 29.4 ms |
| 16 kB | 5.03 ms | 27.6 ms |

Each right signature was accepted, and 190 of 190 changed keys, signatures, messages and lengths were refused, for both W. With W=8 the larger message was faster: its signature needed 4,335 chain steps against 4,845 (counted from the vectors). A least-squares fit of the four times gives about 4.8k cycles per chain step and 4.3k per 64-byte block of message. `-Os` takes 24 percent longer.

The same program builds for the LP-MSPM0G3507, LP-MSPM33C321A and LAUNCHXL-F2800137 (a C28x, where a char is 16 bits). It has not run on them: `logs/size-*.txt` are build sizes only.

```bash
bash bench/build.sh am243x O2
python3 bench/run.py --serial <probe serial> --board am243x --load "<command that loads and starts bench's lms.out>"
```

The load command for this board is in [sensor-fusion-bench](../../ports/sensor-fusion-bench/README.md).

## What is checked

`test/run.py` on a Mac, all passing (`logs/test-run-host.txt`, ends `ALL OK`):

- Trees of height 5 with W of 1, 2, 4 and 8: four leaves each accepted; every bit of key, message and signature flipped, none accepted; another key refused.
- A two-level HSS signature accepted, and refused when the lower key is changed.
- Mbed TLS's test data: seven signatures made by pyhsslms, hash-sigs and hsslms accepted, five malformed ones refused.

On the LP-MSPM0G5187 (2026-12-19, logs in `ports/uart-update-mspm0/logs/signed/`):

- Update, refused damage, rollback and resume: 3 of 3 runs, 0 fails (`run1.txt` to `run3.txt`).
- Every attack in the table below refused, with the good image still running after each (`attack.txt`; the damaged-image answer 3 is in `run1.txt` to `run3.txt`).
- 52 resets, 28 spread over an update and 24 over its final step: a bootable image followed every one (`reset-test.txt`, `end-step.txt`).

Not done: RFC 8554's own test cases, a power cut, other boards, resistance to power or fault attacks, and a review by a cryptographer.

```bash
cd portability/lms-verify
python3 test/run.py --mbedtls <mbedtls>/tests/suites/test_suite_lms.data
```

You should see `ALL OK`. TI's SimpleLink Low Power F3 SDK 9.21 has that file under `source/third_party/mbedtls`.

## Sign with care: a key has state

Each leaf may sign once. **Two signatures from one leaf let others forge a third.** `host/lms_sign.py` writes the next leaf number to disk before it signs. Never copy a key file, restore it from a backup or commit it. A key of height 10 makes 1024 signatures; failed tries count.

```bash
python3 host/lms_sign.py keygen my.key
python3 host/lms_sign.py sign my.key image.bin image.sig
python3 host/lms_sign.py verify my.key.pub image.bin image.sig
```

## In the UART bootloader

`SIGNED=1 bash build.sh` in [ports/uart-update-mspm0](../../ports/uart-update-mspm0/README.md) builds it. The signature covers the program, its version, its length and the address it is linked for, and travels at the end of the image, so the serial protocol is unchanged.

| Meant to be refused | Answer code |
|---|--:|
| Damaged image | 3 |
| No signature, another key, a changed bit, another version or the other slot | 7 |
| A correctly signed image that is not newer than the confirmed one | 8 |

The image is checked after the last block, before its header is written, and again at each start. `host/attack.py` tries the signature and version cases on a board.

**The first install must erase the confirm log too**, or the board can stop at every start: [the cause and the command](../../ports/uart-update-mspm0/README.md#faq).

The public key sits in the bootloader's flash. Nothing in hardware protects it: a faulty application or a debugger can still replace the bootloader.

## Use it elsewhere

`lms_verify.c` needs no heap, no operating system and no 8-bit type, and it builds for the C28x (2.7 kB at `-O2`, `logs/size-f2800137-O2.txt`), where it has not run. Call `lms_hss_verify(pub, sig, sig_len, parts, n)`: 1 means right, 0 means anything else.

Files here are BSD-3-Clause. Written 2026-12-19; the host test run is 2026-12-20 on macOS 26.5.1 with Apple clang 17.0.0. Tool versions for the LP-MSPM0G5187 runs are in [its results](../../ports/uart-update-mspm0/RESULTS.md). The LP-AM243 logs do not record the compiler version.

## Against the written expectations

`EXPECTATION.txt` and `EXPECTATION-cores.txt` were written before the first build and not edited afterwards.

- **Signature size:** expected 4 bytes too many.
- **Time on the LP-MSPM0G5187:** expected 40 to 75 ms for the signature plus 70 to 115 ms for hashing a 57 kB image. Hashing takes about 227 cycles a byte (computed from the 5 kB and 53 kB timings), not the 100 to 160 expected; the cause was not measured.
- **Time on the LP-AM243:** expected 0.8 to 1.4 million cycles with W=4; measured 2.7 million. Suspected cause: the C code feeds the hash one byte at a time. Whether that or the round code costs more was not measured.

## Next step

Run `python3 test/run.py` on your computer to see `ALL OK`, then follow [ports/uart-update-mspm0](../../ports/uart-update-mspm0/README.md) to build the signed bootloader.
