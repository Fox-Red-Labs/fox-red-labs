# What changed when the first 64 kB of flash on the LP-MSPM33C321A was write-protected

Changing 8 bytes of the boot configuration (NONMAIN) made the LP-MSPM33C321A development kit refuse debugger writes into bank 0 sectors 0 to 31, 0x10000000 to 0x1000FFFF, where a bootloader lives. A program of 0x1000F800 failed 3 of 3 times and left main flash unchanged; a write at 0x10010000, just above the range, worked. The saved NONMAIN went back, and main flash and NONMAIN read back equal to the backup 3 of 3 times.

This page is a result, not a recipe. The command lines, flags and hex files of this run were not kept, so the page gives no steps for writing NONMAIN. Only the backup and verify script and the saved logs are in the folder. Writing a wrong NONMAIN can leave a chip unusable for good (see the risk below).

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md). **NONMAIN** is the chip's boot-settings flash region, **BCR** the boot configuration in it, **BSL** the ROM bootloader, **SWD** the debug port, **DSLite** the command-line flash tool of TI's UniFlash and CCStudio (no version was recorded), **SysConfig** TI's configuration tool. 1 kB = 1,024 bytes. Run 2026-12-14 on one board, with SysConfig 1.28.0 and MSPM33 SDK 1.04.00.00 (`src/proposed.syscfg`, `PLAN.md`).

## Results

| Row | Value | Log |
|---|---|---|
| Bytes changed in NONMAIN | 8 of 8,192 | `logs/nonmain-diff.txt` |
| Write of the 2 kB sector at 0x80101800 | 2.5 s start to exit, DSLite reports it verified | `logs/write.txt` |
| All 8 kB of NONMAIN against the proposed image | equal, 2 of 2 reads | `logs/readback-8k.txt` |
| Program of 0x1000F800, inside the range | failed 3 of 3; main flash equal to the backup each time | `logs/proof-3runs.txt` |
| Program of 0x10010000, above the range | worked, 1 run | `logs/proof-3runs.txt` |
| Restore of the saved sector | 2.5 s, DSLite reports it verified | `logs/restore-write.txt` |
| After restore and reset | main flash and NONMAIN equal to the backup, 3 of 3 reads | `logs/restore-verify.txt` |

## What changed

The kept diff (`logs/nonmain-diff.txt`) shows 8 bytes, both inside the BCR at 0x80101800:

- The protection word at 0x801018E8 went from 0xFFFFFFFF to 0x00000000 (bit n clear protects sector n).
- The BCR CRC at 0x8010194C went from 0x7B106534 to 0x1D675C01. The log shows a separate CRC-32 gave the same value.

The bytes outside the BCR and BSL structures are identical. `src/baseline.syscfg` and `src/proposed.syscfg` differ in two lines: the header comment, and the added `bank0WriteEraseProtectSectors` line listing sectors 0 to 31. Debug access, SWD, mass erase, factory reset, passwords, the BSL and NONMAIN write protection stay as they were (`PLAN.md`).

## What the logs show

- **Backup before the write.** Main flash (1,024 kB) and NONMAIN (8 kB), each read twice and identical (`logs/backup-before-write.txt`). The script is `tools/benchmark/backup.py`, `save` then `verify <backup folder> --probe <probe serial>`.
- **Verify only, before the write.** DSLite verification of the proposed 2 kB image against the unwritten chip failed at the changed word: `Values at address 0x801018E8 do not match (expected: 0x00, actual: 0xFF)`. The saved image verified (`logs/dslite-verify-only.txt`).
- **The write.** DSLite printed `Program verification successful for` the proposed file. The erase setting in use was `Erase NONMAIN memory only`; the allowed values are in `logs/dslite-settings.txt`.
- **The protection.** Each of 3 programs of one changed byte at 0x1000F800 printed `Memory write failed: Timed out waiting for target to halt`. After each, the backup check printed `main flash: ... MATCH` and `NONMAIN ... DIFFERENT` (the protection word changed). The control program at 0x10010000 verified (`logs/proof-3runs.txt`).
- **The way back.** The saved sector was written again, the board reset, and the backup check printed MATCH for both main flash and NONMAIN, 3 of 3 times (`logs/restore-verify.txt`).

## Risk, in the manual's terms

Writing NONMAIN can leave the chip without a way back. The MSPM33 C3-Series Technical Reference Manual, SLAU962B (https://www.ti.com/lit/pdf/slau962), says:

- Section 2.6.1.8, Boot Fail Handling: after a "boot configuration data integrity error" the boot logic retries up to three times. If the third fails, the application is not started until a brown-out or power-on reset. The section does not say what SWD or the factory reset do in that state.
- Section 1.4.1, note: after a BSL factory reset, if "a valid configuration is not programmed back", the device "will assume a maximally restrictive state upon the next reset cycle, and it will not be possible to access the device via SWD or the BSL". The note is about an erased configuration, not a wrong CRC. It is the only statement in the manual about an invalid configuration.

`logs/recovery-ready.txt` lists two recovery paths and was written, not run. Do not use the BSL factory reset (the note above). The CCStudio GEL command (GEL is CCStudio's scripting language) `MSPM33_Mailbox_FactoryReset_Auto` erases main flash.

## What this does not show

- **A recipe.** The page does not say how to make the hex files or which flags to pass.
- **An application erasing the bootloader.** Only the probe's program was tried.
- **A cut write, a wrong CRC, a factory reset.** None was tried; the recovery paths were not run.
- **What the DSLite erase mode erases.** The setting is undocumented. Here the other 6 kB of NONMAIN and all of main flash read back unchanged.
- **Why the failure reads as a time-out.** The text does not name write protection; the link rests on 3 failures, unchanged bytes and one working write above the range. Cause of the text: cause not known.
- **A chip that no longer connects.** Not seen; cause not known.
- **One board, one write size** (one byte).

Next: the bootloader this protects is [mcuboot-mspm33](../mcuboot-mspm33/README.md).
