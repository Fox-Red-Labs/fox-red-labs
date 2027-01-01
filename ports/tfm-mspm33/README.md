# TF-M with PSA crypto, storage and attestation on the LP-MSPM33C321A

TI's MSPM33 SDK 1.04.00.00 ships Trusted Firmware-M (TF-M, Arm's reference firmware for the chip's secure world) for this chip. It builds with GCC 14 after one compiler flag and runs on the board. A non-secure program (the code that runs outside the secure world) passed 10 of 10 checks in each of 3 runs; the checks are our own, they call the PSA APIs (Arm's Platform Security Architecture calls for crypto, storage and attestation) and are not Arm's PSA Arch Test suite. Status: **runs**. A run leaves 6.0 kB in the board's data flash; read "Before you flash" first.

Terms: [vocab](../../docs/vocab.md); board notes: [FAQ](../../mspm33c321a/FAQ.md), [AGENTS.md](../../mspm33c321a/AGENTS.md). **NONMAIN** is the flash area that holds boot settings; **data flash** is the separate 32 kB flash bank at 0x80000000. **DSLite** is the command-line loader that comes with CCStudio; **OpenOCD** is the open-source debugger tool. **DWT** is the Arm cycle counter inside the core. **bss** is RAM for zero-filled variables. An **attestation token** is a signed report of the device's identity and state. **SHA-256** is a hash, **HMAC** a keyed hash that proves who made a message, **AES** a block cipher. An **ELF** file is the linker's output (`.axf` here). `FAILWEPROT` is the flash controller's status bit for a command refused by write and erase protection. 1 kB = 1,024 bytes.

Checked 2026-12-14 on an Intel Mac with: MSPM33 SDK 1.04.00.00; arm-none-eabi-gcc 14.3.1 (GNU Tools for STM32 14.3.rel1 build) and CMake 4.5.1 (`logs/tool-versions.txt`); DSLite 21.0.0.4166 (CCStudio 21.0.1); TI's OpenOCD (ti-release cb22a31e); Python 3.9 with pyserial for `host/run.py`; one LP-MSPM33C321A.

## What you get

| Item | Value | Method | Source |
|---|---|---|---|
| Checks passed | 10 of 10 in each of 3 runs | `host/run.py` resets the board and reads the console | `logs/run1.log` to `run3.log` |
| Secure image (TF-M, crypto, ITS, PS, attestation) | 117.7 kB binary, 51.9 kB RAM (bss) | `arm-none-eabi-size` | `logs/size.txt` |
| Non-secure image | 8.7 kB ours; 6.6 kB the SDK's unchanged example | same | `logs/size.txt` |
| NONMAIN bytes in any image | 0 | `nonmain_check.py` on all three ELF files | `logs/nonmain-report.txt` |
| SHA-256 of 1 kB, software | 79.4k cycles | DWT around one `psa_hash_compute` | check 04 |
| HMAC-SHA-256 (RFC 4231 case 1) | 28.8k cycles | one `psa_mac_compute` | check 05 |
| AES-128 single block | 9.5k cycles | one `psa_cipher_encrypt` | check 06 |
| 16 random bytes | 61.9k cycles | `psa_generate_random` | check 07 |
| `psa_ps_set` (writes data flash) | 3.616, 3.614 and 3.615 million cycles in runs 1 to 3 | one call per run | check 08 |
| Attestation token, 335 bytes | 48.1 million cycles | one call | check 10 |

ITS and PS are TF-M's internal and protected storage. The crypto and attestation cycle counts were the same to the digit in all 3 runs. The core clock was not read, so there is no time in seconds. `mspm33c321a/AGENTS.md` records the chip's hardware hash block at 1.9k cycles per kB at 32 MHz; TF-M here used software hashing (the platform folder has no hash driver), 42 times more cycles.

## Before you flash

Running TF-M writes the board's data flash. Back up main flash, NONMAIN and data flash first, each read twice and compared ([board README](../../mspm33c321a/README.md) step 2).

To clear it afterwards, use the register sequence below. TI's OpenOCD `flash erase_sector 2 0 14` printed `FAILWEPROT` on every sector in all 3 tries (`logs/dataflash-restore.txt`, `logs/dataflash-restore-2.txt`). Why the data-bank erase fails in OpenOCD is not known. DSLite's "Erase DATA memory only" setting was not tried: DSLite crashed on start. What a DSLite program load erases is set by the connection file's flash settings, which were not logged, so after step 3 compare the data flash with your backup.

With the core halted, for each sector n from 0 to 14 (address 0x80000000 + n * 0x800), run in OpenOCD:

```
mww 0x500431D0 0
mww 0x500431D4 0
mww 0x50043104 0x42
mww 0x50043120 <address>
mww 0x50043100 1
sleep 150
mdw 0x500433D0 1
```

The registers, from the SDK's `hw_flashctl.h`: 0x500431D0 and 0x500431D4 are CMDWEPROTA and CMDWEPROTB (write and erase protection), 0x50043104 is CMDTYPE (0x42 is a sector erase), 0x50043120 is CMDADDR, 0x50043100 is CMDEXEC and 0x500433D0 is STATCMD (status). You should see `00000003` for each sector (`logs/dataflash-restore-2-att3-openocd.txt`). The first two writes (the protection words) go back to all ones after every command, so repeat them per sector. Then read the data flash twice: all 0xFF, sha256 2d864c0b789a4321 as before the run (`logs/dataflash-restore-2-readback.txt`).

## Steps

1. Run `python3 ports/nonmain-check-mspm33/host/nonmain_check.py <image>.axf` on each image first. Each reports `No BCR or BSL content in this file` (`logs/nonmain-report.txt`). The secure image loads at 0x10000000, the non-secure image at 0x00080000 and 0x00082200; none is at 0x80100000 or 0x80101800.
2. Build: `python3 -m venv <venv>` and `<venv>/bin/pip install -r <SDK>/source/third_party/trusted-firmware-m/tools/requirements.txt`, then `VENV=<venv> bash build.sh`. Optional variables: `SDK_ROOT` (default: `mspm33_sdk_1_04_00_00` under `/Applications/ti` or `~/ti`), `SCRATCH` (default `~/tfm-mspm33-scratch`). It fetches TF-PSA-Crypto v1.1.0 from GitHub while configuring. You should see `built <scratch>/build` (`logs/build-out.txt`). `NS_ONLY=1 bash build.sh` rebuilds only the non-secure program, `src/main_ns.c`.
3. Flash both ELF files, `<build>/ns-ours/bin/tfm_ns.axf` and `<build>/spe/bin/tfm_s.axf`, in one call: `<CCStudio>/ccs/ccs_base/DebugServer/bin/DSLite flash -c <ccxml> -e -f -v tfm_ns.axf tfm_s.axf` (non-secure first, so the secure entry sets the start). `-f` loads, `-v` verifies and `-e` prints progress; none of them is an erase option (`logs/dslite-flash-help.txt`). The kept flash log is the output of this call; its command line was not kept. `<ccxml>` is the connection file the board README step 2 writes. You should see `Program verification successful` (`logs/flash-1.log`).
4. Run: `python3 host/run.py --port <console> --probe <probe serial> --log logs/my-run1.log --expect 10`. `host/run.py` finds `xds110reset` in CCStudio under `/Applications/ti` or `~/ti`; set `XDS110RESET` to override. You should see `checks 10 pass 10 RUN OK` and the elapsed seconds; the new log ends `SUMMARY 10 of 10 PASS` and `DONE` (the saved run is `logs/run1.log`). (The default `--expect` was 11 until 2026-12-14, which printed `RUN FAILED` for a correct run.)
5. Clear the data flash with the sequence in "Before you flash".

## Build notes

The SDK example prints the PSA version. `src/main_ns.c` adds calls for hash, MAC, AES, random, protected storage and attestation, graded against NIST SHA-256 "abc", RFC 4231 case 1 and FIPS-197 C.1. GCC 14 treats the SDK startup file's call to `SystemInit` without a declaration as an error: `implicit declaration of function 'SystemInit' [-Wimplicit-function-declaration]` at `startup_mspm33c321a_s.c:227` (`logs/gcc-startup-warning.txt`, the line as the warning it becomes with the flag). `build.sh` passes `-Wno-error=implicit-function-declaration`. TI's page asks for GCC 12.2 or newer.

## Limits

- Secure-world services were called from one non-secure program only; no fault injection, no key lifetime beyond a volatile key.
- Attestation uses the platform's sample keys; the token was not verified against a public key.
- The hand-built split in [trustzone-mspm33](../trustzone-mspm33/README.md) is 5.2 kB of secure flash against 117.7 kB here; TF-M adds services that port does not have.
- Observed, cause not known: DSLite crashed on start with `Segmentation fault` several times while the Mac was under load; a retry 20 to 30 seconds later worked. The flash and the 3 runs were not affected once it ran. No crash text was kept.

## Board state

Main flash was restored from the backup and read back equal (`logs/restore-frl.log`, sha256 be624b9b29077da0). NONMAIN was never written and reads back equal. The data flash was blank before the run and read blank twice after the register-level erase. The cause of OpenOCD's `FAILWEPROT` on the data bank is not known.

## Source and license

Our files (`build.sh`, `host/run.py`, `src/main_ns.c`) are BSD-3-Clause; `src/main_ns.c` is built on the SDK's TF-M "empty" example and keeps its Texas Instruments copyright and BSD-3-Clause notice. The image links TF-M (BSD-3-Clause, Arm, per its `license.rst`) and TF-PSA-Crypto, which its own LICENSE file states is dual-licensed Apache-2.0 or GPL-2.0-or-later, at your choice. Nothing from the SDK is copied into this folder; the build reads it in place. A product that ships this image distributes code under those licenses, and its maker reads their terms.

## FAQ

- `implicit declaration of function 'SystemInit'` stops the build: GCC 14 error on the SDK file (the log of the stopped build was not kept; `logs/gcc-startup-warning.txt` is the same line as a warning). Pass `-Wno-error=implicit-function-declaration` (`build.sh` does). Cause: the SDK's own missing declaration.
- `RUN FAILED` with 10 checks passing: an old `--expect 11`. Use `--expect 10`.
- `Segmentation fault` from DSLite on start: retry after 20 to 30 seconds. Cause not known.
- `FAILWEPROT` from OpenOCD on the data flash: use the register sequence above. Cause not known.

Next: back up, build, flash, run with `--expect 10`, then clear the data flash with the sequence above.
