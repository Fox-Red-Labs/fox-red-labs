# Write-protect the first 8 kB of flash on the LP-MSPM0G5187

Changing 5 bytes of NONMAIN, the chip's boot configuration flash, made the debug probe's flash loader refuse a write to sector 7 of main flash 3 of 3 times, while the sector at 0x2000 still programmed 3 of 3 times. The LaunchPad development kit was then restored to its saved NONMAIN. This page is a result, not a recipe: the command lines of the proof runs were not kept (see "What was not kept"). NONMAIN decides how the chip boots; TI's guide SLAAEO4 says that if the BCR configuration data fails the CRC check during boot "a catastrophic boot error results" (section 3.1.8.1), and that an empty NONMAIN "permanently locks the device" (section 7.2). Read "The risk" before you touch it.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md). **NONMAIN** is the flash region that holds the boot configuration, **BCR** the boot configuration record in it, **BSL** the ROM bootloader. 1 kB = 1,024 bytes. Run 2026-12-14 on one board with DSLite, SysConfig and the MSPM0 SDK; no kept log prints their versions, and the host operating system was not recorded.

| Result | Value | Log |
|---|---|---|
| Bytes changed in the 512-byte NONMAIN image | 5: one byte of the protection word and the 4-byte BCR CRC | `logs/nonmain-diff.txt` |
| Sectors protected | 0 to 7, which is 0x0 to 0x1FFF (8 kB) | `logs/nonmain-diff.txt` |
| Program of changed sector 7 (0x1C00) | refused 3 of 3 | `logs/proof-3runs.txt` |
| Program at 0x2000 (not protected) | verified 3 of 3 | `logs/proof-3runs.txt` |
| Main flash after each refused write | equal to the backup 3 of 3 | `logs/proof-3runs.txt` |
| NONMAIN write and restore | 2.7 s and 2.6 s, both verified | `logs/write.txt`, `logs/restore-write.txt` |
| After the restore | main flash and NONMAIN equal to the backup, 3 of 3 reads | `logs/restore-verify.txt` |

Detail: PLAN.md, RESULT.md.

## What was changed

`logs/nonmain-diff.txt` compares the saved NONMAIN with the proposed one, byte by byte:

```
  0x00C..0x00F  staticWriteProtectionMainLow       old ffffffff  new 00ffffff
  0x0B4..0x0B7  BCR CRC (userCfgCRC)               old 2212fa31  new 9cbca3eb
differing bytes: 5 in 2 field(s); unnamed: 0
```

Bit n of the protection word is 1 kB sector n and 0 means protected; the new word is 0xFFFFFF00, sectors 0 to 7. The CRC changes from 0x31FA1222 to 0xEBA3BC9C. SysConfig produced the new image from `src/proposed.syscfg` (generated C in `src/generated/`); `src/diff_nonmain.py` checked both CRCs a second way, and the log shows `OK` for the backup and the proposal. Debug access, the SWD port, the BSL and the factory reset mode are enabled before and after, with no passwords.

## The risk

NONMAIN decides how the chip boots. TI's MSPM0 NONMAIN Flash Memory Configuration Guide (SLAAEO4, November 2025) says:

- Section 3.1.8.1: "If the BCR configuration data fails the CRC check during boot, a catastrophic boot error results." Then: "The BSL is not invoked, even if the BSL was configured as enabled", "The user application is not started", "No application debug access is enabled", and "A pending SWD factory reset command, if enabled or enabled with password, is honored". The boot is retried up to 3 times, after which "no further boot attempts are made until the next BOR or POR". Section 8.2.1: forcing the BSL by its invoke pin "is not viable" when the "NONMAIN configuration has CRC check failure".
- Section 1, note: "After erasing the NONMAIN flash, verify that the proper value loads into the NONMAIN flash. Failure to verify the load results in permanently locking the device after the next BOOTRST." Section 7.2: "If the device resets, the empty NONMAIN permanently locks the device." Section 8.1.2.2: "loading the incorrect NONMAIN configuration can result in device entering a permanently locked state."

The guide gives no recovery for an erased NONMAIN. The G-series technical reference manual (SLAU846) was not read, so the boot-failure text is not checked against this chip's own manual.

What ran: one NONMAIN write of 5 changed bytes and one restore. What did not: a cut write, a bad CRC, and a factory reset on this chip.

## What the logs show

- **Write and restore.** DSLite printed `info: CORTEX_M0P: Program verification successful for ...` for the NONMAIN write (2.7 s, `logs/write.txt`) and for the restore (2.6 s, `logs/restore-write.txt`). The erase selection was "Erase MAIN and NONMAIN necessary sectors only" with both resets off (`logs/dslite-write-settings-check.txt`).
- **Refusal.** Writing a changed sector 7 printed, 3 of 3 times (`logs/proof-3runs.txt`):

```
error: CORTEX_M0P: Flash Programmer: Sector 7 at address 0x1c00 erase failed 
error: CORTEX_M0P: File Loader: Memory write failed: Flash loader exited with flash error.
```

- **Control.** Writing the same bytes at 0x2000 printed the verification line 3 of 3 times.
- **Main flash.** After each refused write it read back equal to the backup (`main flash: read back sha256 f09c5d6f9c4136a5, backup f09c5d6f9c4136a5: MATCH`). The NONMAIN line read `DIFFERENT`, `a45a05eac46075d0` each time, since NONMAIN had been changed.
- **Restore.** Three reads after the restore matched on both main flash and NONMAIN (`logs/restore-verify.txt`).

## What was not kept

The command lines of the proof runs, the file the read-back of the written NONMAIN was compared with, and any reset between the write and the proof were not kept, so the page gives no steps. No result is given for that read-back: the comparison output was not saved. The time NONMAIN stays empty during a write was not measured.

## FAQ

- **`Sector 7 at address 0x1c00 erase failed` when you write the first 8 kB.** The protection word above covers sectors 0 to 7, and the sector at 0x2000 programmed normally in the same runs. `ports/uart-update-mspm0/flash.sh`, `restore.sh` and `tools/recovery/mspm0_recover.sh` write that range; they were not run while protected.
- **A failed load still prints `rc=0` in `logs/proof-3runs.txt`.** Cause not known. The `error:` lines are the signal.
- **The probe cannot connect after a NONMAIN write.** Not seen in this run; cause not known. DSLite lists `AutomaticFactoryReset` (`logs/dslite-ops-settings.txt`) and the guide names it in section 8.2.3. It was never run on this chip; `logs/recovery-ready.txt` has the plan.

## What this does not show

- **Only sector 7.** Sectors 0 to 6 were not tried.
- **Only the probe's flash loader.** An application that erases its own bootloader was not tried.
- **One board, one write.**

Next: the bootloader of [ports/uart-update-mspm0](../uart-update-mspm0/README.md) sits in 0 to 0x1FFF, the range protected here.
