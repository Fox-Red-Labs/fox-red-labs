# A signed firmware update on the LP-MSPM33C321A, all in main flash, no NONMAIN write

MCUboot, the bootloader from the MSPM33 SDK, runs as the first image at 0x10000000 on the LP-MSPM33C321A. It keeps two 128 kB slots, checks an ECDSA P-256 signature on the image in each, swaps in a newer signed image, refuses an image with one flipped bit or a signature from another key, and finishes a swap after a reset in the middle of it. The bootloader is 16.9 kB of flash and 5.0 kB of RAM with the SHA-256 in software, or 18.5 kB and 5.0 kB with SHAW, the chip's SHA-2 hash block. Nothing here writes NONMAIN (the boot configuration area), so the board stays recoverable; the price is that nothing is locked either (see "What this does not show").

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md). 1 kB = 1,024 bytes. Checked 2026-12-14 with MSPM33 SDK 1.04.00.00 and TI Arm Clang 5.1.1.LTS (`logs/size.txt`), on one LP-MSPM33C321A.

## What you get

| Item | Value | Source |
|---|---|---|
| Bootloader flash, SHA-256 in software | 16.9 kB | `logs/size.txt` (exact bytes) |
| Bootloader flash, SHA-256 in SHAW | 18.5 kB | `logs/size.txt` |
| Bootloader RAM, 1 kB stack and 256 B heap included | 5.0 kB (software or SHAW) | `logs/size.txt` |
| Boot check of a 50.8 kB image, steady state | 28.2M cycles = 176.5 ms (software); 21.1M cycles = 131.8 ms (SHAW), at 160 MHz | `logs/summary.txt` |
| Hash time saved by SHAW | 7.16M cycles = 44.7 ms | difference of the two lines above |
| Swap of a new 50.8 kB image, reset to the "BL boot" line | 1.86 to 1.93 s (software), 1.78 to 1.83 s (SHAW) | `logs/summary.txt` |
| Runs and checks | 3 runs of 23 checks with each bootloader, 69 of 69 each | `logs/run-sw1.txt` to `run-hw3.txt` |
| Resets inside a swap | 24 with each bootloader (8 a run); a bootable image after every one, and v2 running once the swap finished | the same logs |
| NONMAIN | not written: the build refuses a map with bytes in BCR_CONFIG or BSL_CONFIG (`build.sh`), and the NONMAIN read back after all runs equals the one saved first | `logs/restore.txt` |

Sizes, builds and the files in this folder: [RESULTS.md](RESULTS.md). The cycle counts come from the chip's DWT cycle counter around `boot_go()`; milliseconds are cycles divided by the 160 MHz that SysConfig sets. The clock was not compared with the host over minutes, so the milliseconds are as exact as that setting. Cycle counts were identical in every steady-state reset (10 resets a run, 3 runs a variant).

## The proof

`host/mcuboot_test.py` drives one run over the back-channel serial port (UC12, PA10 TX, 115200) and the probe. It writes images with the CCStudio scripting loader, resets the board with `xds110reset`, and reads the bootloader's status line and the application's lines.

| # | Check | Result in every run |
|---|---|---|
| 1 | A signed v1 in the primary slot boots | `BL boot ... ver=1.0.0` and the application prints `APP v1` |
| 2 | A signed v2 written to the secondary slot is taken | swap, then `ver=2.0.0` and `APP v2`; the next reset shows no second swap |
| 3 | An image with one flipped bit (byte 0x1000, bit 0 of the signed v2) is refused | `BL err: Image in the %s slot is not valid!`, v2 keeps running, the next reset swaps nothing |
| 4 | An image signed with another key is refused | the same line, v2 keeps running, nothing swapped |
| 5 | Eight resets at random points inside a swap | a bootable image every time, then v2 after the swap finishes. 22 of 24 (software) and 21 of 24 (SHAW) second boots were longer than a steady boot, so swap work was left when the reset hit; in the others the swap had already finished |

The bootloader prints only the first line of a refusal to keep the image small. `sw` is TI's software SHA-256, `hw` is the SHAW block fed by DMA; both pass the same 23 checks. The signed v2 images are padded to the slot with MCUboot's trailer and marked confirmed, a permanent upgrade.

## Steps

Run from the top of a repository clone with the board connected. One program can use the probe at a time. The proof writes main flash from 0x10000000 to 0x1004FFFF (320 kB: bootloader, primary slot and secondary slot, `logs/size.txt`). **Save all of main flash first**, and restore it at the end.

1. Save the flash and NONMAIN (each read twice and compared; the command prints a hash for each and the backup folder):

```bash
python3 tools/benchmark/backup.py save mspm33c321a --probe <probe serial>
```

You should see `main flash: 1048576 bytes, read twice, identical, sha256 ...` and a `Backup:` line. Keep that folder and the hash.

2. Install the host tools in a virtual environment and build (builds both bootloaders and four signed images under `out/`, and makes two test keys under `out/keys`):

```bash
python3 -m venv .venv-mcuboot && .venv-mcuboot/bin/pip install click cryptography cbor intelhex pyyaml pyserial
IMGTOOL_PY=$PWD/.venv-mcuboot/bin/python ports/mcuboot-mspm33/build.sh
```

You should see `built`, and the signed images under `ports/mcuboot-mspm33/out/img`.

3. Write the bootloader and v1 with the CCStudio scripting loader (it erases only the sectors each file covers):

```bash
ports/mcuboot-mspm33/host/ccs.sh <probe serial> load 0x10000000 ports/mcuboot-mspm33/out/bl-sw/bl.bin 0x10010000 ports/mcuboot-mspm33/out/img/v1.bin
```

4. Reset the board and read the console. `xds110reset` is in the CCStudio folder `ccs_base/common/uscif/xds110`:

```bash
xds110reset -s <probe serial> -a toggle -d 50
python3 -m serial.tools.miniterm /dev/cu.usbmodem<probe serial>1 115200
```

You should see `BL boot slot=0x10010000 ver=1.0.0` and then `APP v1 tick` lines. Close the console, write v2 to the secondary slot with `ports/mcuboot-mspm33/host/ccs.sh <probe serial> load 0x10030000 ports/mcuboot-mspm33/out/img/v2.bin`, reset again, and wait about 2 s: `ver=2.0.0`.

5. Run the whole proof, three runs of each bootloader (217 to 318 s a run in the logs):

```bash
PYTHON=$PWD/.venv-mcuboot/bin/python ports/mcuboot-mspm33/host/run_all.sh <probe serial>
python3 ports/mcuboot-mspm33/host/summary.py
```

6. Restore the saved flash with the same tool and check it:

```bash
python3 tools/benchmark/backup.py restore <backup folder from step 1> --probe <probe serial>
python3 tools/benchmark/backup.py verify <backup folder from step 1> --probe <probe serial>
```

You should see `main flash: OpenOCD program and verify done`, then a read back with `MATCH` for main flash and for NONMAIN, as in `logs/restore.txt`. NONMAIN is read and compared, never written.

## FAQ

- **A sector-range erase fails on every sector.** DSLite's and CCStudio's range settings (`FlashEraseSectorsStartAddress`, `FlashEraseSectorsEndAddress`) are offsets from the start of main flash, where 0 is the first sector, not addresses. `host/flash.sh` and `host/ccs.js` pass offsets.
- **ECDSA verification fails for an image you just signed.** `board/mcuboot.syscfg` includes the PKA module, which makes `SYSCFG_DL_PKA_init` run before `boot_go`. A SysConfig file without it has no PKA set-up before the signature check.
- **The console prints `BL start` and nothing more, or DSLite cannot connect.** The bootloader may be stopped in a fault or a reset loop. Connect with wait-for-debug (`host/ccs.sh <probe serial> inspect 2` prints where the core stopped) and write a working image with `host/ccs.sh <probe serial> load`; no mass erase is needed.
- **The scripting loader answers `Module Closed`.** Another program is using CCStudio's scripting server (`logs/run-sw1-first-attempt.txt`). `host/ccs.sh` retries 15 times, 8 s apart.
- **`mcuboot_test.py` stops with `SerialException` after a reset** (`logs/run-sw1-second-attempt.txt`). The traceback says "multiple access on port?": close any console on the port. The script reopens the port after a reset.
- **No UART lines for 30 s after a load.** Seen once, in an aborted run; cause unknown. Reset the board and read the console again.
- **A signed image runs but the bootloader says it is not valid.** Check that it was signed with `--align 8 --header-size 0x200 --slot-size 0x20000 --pad` (`host/sign.sh`); header size and alignment must match `board/layout.h` and the flash driver.
- **`imgtool` stops at `import cbor` or `import click`.** Install the five packages named in step 2 into the Python that runs it (`IMGTOOL_PY`).

## What this does not show

- **No root of trust.** The bootloader is ordinary main flash, so anyone with a debug connection can overwrite it. Immutability needs flash write protection and a debug lock, set in NONMAIN. The signature check protects against a bad update file, not against a person holding the probe.
- **No rollback protection.** The version is printed, not enforced: a signed v1 can replace a running v2.
- **Resets, not power cuts.** The 48 interrupted swaps used the probe's reset line. A supply that falls during a flash program or erase was not tested.
- **ECC on 64-bit programs.** The driver writes 64-bit units, two to a 128-bit flash word (`BOOT_MAX_ALIGN` is 8 in this fork). Whether two programs into one word can leave a bad ECC bit was not isolated; no fault was seen in 48 resets.
- **No transport, no revert.** Images were written with the probe. v2 was confirmed in the file, so the revert-on-next-reset path was not run, and neither was the SDK example's hardware bank swap.
- **One board, one image size.** All swaps moved a 50.8 kB image in 128 kB slots. A larger image, a corrupted trailer and a failing flash write were not tried.
- **Secure state, test keys.** The application runs in the Secure state with no TrustZone. The two signing keys come from `host/keys.sh`, stay under `out/keys` and are not committed; do not use them elsewhere.

## Needs the owner

Each of these writes NONMAIN, the boot configuration or a lock, which this port leaves alone. A mistake on a bank-swapped device can block it (`mspm33c321a/AGENTS.md` trap 1).

1. **Start the bootloader through the boot configuration.** Generate the NONMAIN content with the SysConfig NONMAIN module of the SDK's `customer_secure_code` example, compare it with the SDK's `nonmain_config.txt`, and write it with DSLite's "Erase MAIN and NONMAIN" setting. The NONMAIN saved in step 1 is the way back, and only a connect with wait-for-debug can recover a failed boot.
2. **Lock the bootloader region** against debugger writes and reads, and **lock or password the debug port.** Both are NONMAIN fields; no debugger can undo a locked port without the password or a factory reset.
3. **Choose the signing key policy** (which key signs production, how it is stored) and replace the test key.
4. **A second board** to try item 1 on first.
