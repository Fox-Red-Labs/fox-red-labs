# AES-CMAC image check on the LAUNCHXL-F2800137 (software, 16-bit bytes)

This is not secure boot. A debugger loads this code into RAM, and it reads flash after the chip is already running. Nothing is checked at power-up and no jump is blocked. The chip's own boot-ROM CMAC path was not run, and neither was the DCSM (dual-zone code security module, the chip's flash lock). The code only times a software AES-CMAC over 8 kB and compares the result with a Mac's.

AES-CMAC is a keyed checksum (a message authentication code) of a block of data; RFC 4493 defines it and publishes test messages. The software AES-128 and AES-CMAC here runs on the F2800137's C28x core, where `char` is 16 bits wide. It matches all 4 RFC 4493 test messages and computes a CMAC over the first 8 kB of main flash that equals the value a Mac computes from the saved flash image, in 3 separate loads. One flipped bit changes the result to the Mac's CMAC of the flipped image. Status: runs.

Terms: [docs/vocab.md](../../docs/vocab.md). Checked 2026-12-14 on one board.

## Results

| What | Value | Log |
|---|---|---|
| RFC 4493 vectors (0, 16, 40, 64 bytes) | 4 of 4 match, every pass | `logs/run1.txt` |
| CMAC of 8 kB of flash vs the Mac | equal in 3 of 3 loads (2 passes each) | `logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt` |
| One flipped bit | CMAC differs, and equals the Mac's CMAC of the flipped image | `logs/run1.txt` |
| Time for 8 kB from RAM | 5,654,634 timer counts, identical in all 3 loads; 47.1 ms at the 120 MHz the build selects (not measured) | `logs/run1.txt`, `logs/run2.txt`, `logs/run3.txt`, `logs/clock-config.txt` |
| Cycles per 16-byte block | about 11,000 timer counts (5,654,634 counts over 513 block operations) | `logs/run1.txt` |
| Image | 4.1k RAM words (8.2 kB; exact counts in the log), 0 flash | `logs/size.txt` |

The clock is the configuration in the installed device file, not a measured frequency. Timing is the chip's timer 2 over one flash CMAC; nothing else runs. Sizes use 1 kB = 1,024 bytes. The flash words are packed low byte first, as the debugger's binary read-back writes them.

## Verdict

A software CMAC over 8 kB takes about 47 ms from RAM at the 120 MHz the build selects (not measured). Running it from flash inside a boot path was not tried. The code works on a 16-bit-`char` core once every byte is masked to 8 bits.

## How it works

`board/main.c` makes the S-box at start (no table typed in), expands the key, and runs a streaming AES-CMAC written from FIPS 197 and RFC 4493. Every byte lives in one 16-bit word and is masked to 8 bits after each operation, which is the main 16-bit-`char` trap. The firmware prints one block of text at a time on the probe's serial port (115200 baud): RFC result, flash CMAC, a repeat, and the CMAC with one bit of the first flash word flipped on the way in. `host/check.py` reads two blocks and compares with the Mac's `cryptography` CMAC over the saved flash image.

## Run it

You need a LAUNCHXL-F2800137 on its XDS110 probe, a Mac, CCStudio, and a saved copy of the main flash (256 kB, file `main-flash.bin` in the backup folder).

```
export PROBE=<probe serial> PY=<python with pyserial and cryptography> BACKUP=<folder holding main-flash.bin>
bash proof.sh
```

`proof.sh` reads flash before (equal to the backup), builds, loads the RAM image three times through the probe, checks each over serial, then reads flash again and resets the chip into its flash image. Nothing is written to flash. You should see `checks_failed=0 blocks=2` three times, then `flash after the run equals the backup (cmp, 262144 bytes)` (`logs/run1.txt`, `logs/compare-after.txt`). `load.sh` retries the load up to six times because the debug server sometimes answers "Module Closed" on the first connect.

## Vendor example and the pre-flash check

No vendor software AES or CMAC API exists for this chip in its driver library. A search of the installed C2000Ware 26.02.00.00 shows no `aes` or `cmac` source in `driverlib/f280013x`; its only content match there is `hw_dcsm.h` (the file names `dcsm.c` and `dcsm.h` are the DCSM driver). The package does ship the chip's boot-ROM source: `aes_tables.c` is an AES table file, and `cpubrom_boot.c` calls `CPU1BROM_calculateCMAC` (`logs/c2000ware-aes-search.txt`).

The lab's pre-flash check (`tools/preflight_image.py`) refused the image with `REFUSE (c) ELF entry point 0x00008a24 is outside this chip's flash` (`logs/preflight.txt`). That is expected for a RAM-only load; the image is never flashed.

## Not done

- This is not reviewed cryptography. The code is a plain test implementation, checked only against the RFC 4493 vectors and a Mac. It makes no claim about side channels (timing, power) or key protection. The key is the public RFC 4493 test key.
- The DCSM and boot-ROM secure flash boot path and its CMAC keys: they need a one-time-programmable (OTP) write, which this port does not make. Nothing here writes the security area or reads the OTP.
- Speed in flash instead of RAM, other sizes, Linux, Windows.

## Tools used

CCStudio 21.0.1, TI C2000 compiler 25.11.1.LTS, C2000Ware 26.02.00.00 (driverlib and device files, used unchanged), probe firmware 3.0.0.43, macOS 15 on an Intel Mac, Python 3.13 with pyserial and cryptography 50.0.2 (`logs/tool-versions.txt`).

## FAQ

Problems seen on this board are in the [c2000-launchpad FAQ](../../c2000-launchpad/FAQ.md) and its `AGENTS.md`. Proposed lines are in `BOARD-DOC-LINES.md`.

**The pre-flash check refuses my image.** It refuses an image whose entry point is in RAM. Load it through the probe with `load.sh`; it is never flashed.

**The AES output is wrong although the C looks right.** On the C28x `char` is 16 bits. Keep one byte per word and mask with 0xFF after every shift and xor, as `board/main.c` does.

## Files

`board/main.c`, `board/ram_lnk.cmd`, `build.sh`, `load.sh`, `readback.sh`, `proof.sh`, `host/check.py`, `host/load.js`, `host/flash_readback.js`, `EXPECTATION.txt`, `BOARD-DOC-LINES.md`, `logs/`. All source here is our own; no upstream code is copied.
