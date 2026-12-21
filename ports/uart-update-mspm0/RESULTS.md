# uart-update-mspm0: measurements, changes from the AM13 port, reset tests

Terms: [vocab](../../docs/vocab.md). Back to the [README](README.md). Board: LP-MSPM0G5187 Rev. A, run on 2026-12-14. 1 kB = 1,024 bytes. Tool versions: `logs/versions.txt`.

## Measurements

| What | Value | Log |
|---|---|---|
| Bootloader flash | 7.2 kB (limit 8 kB) | `logs/size.txt` |
| Bootloader RAM | 2.1 kB, including a 1 kB stack | `logs/size.txt` |
| Test application | 4.9 kB flash, 1.0 kB RAM including a 1 kB stack | `logs/size.txt` |
| Large test image | 52.9 kB, 91 percent of the 58 kB image limit | `logs/size.txt`, `logs/run1.txt` (`max_len`) |
| Update of the 4.9 kB image | 0.260 s five times and 0.259 s once in `run*.txt`; 0.259, 0.259, 0.260 s in `measure-small-*.txt` | `logs/run1.txt` to `run3.txt`, `logs/measure-small-1.txt` to `-3.txt` |
| Update of the 52.9 kB image | 2.200 s in all three runs: 0.030 s start frame, 2.120 s data (53 blocks), 0.050 s end frame | `logs/measure-big-1.txt` to `-3.txt` |
| SDK flash driver in that update | 0.584 s: 54 sector erases at 2,558 us (0.138 s), 3,388 programs of 16 bytes at 131 to 132 us (0.446 s) | `logs/measure-big-1.txt` |
| Serial link in that update | 1.536 s, which is 29 ms per 1 kB block (data time minus driver time, divided by 53) | `logs/measure-big-1.txt` |
| Program time per 8-byte word | about 66 us (half of the 16-byte time; computed) | `logs/measure-big-1.txt` |
| Start-up added, confirmed boot, `verify_us=2086` | 52.3 ms (52,271 to 52,473 us): 50.0 ms update window, 2.09 ms image checks | `logs/reset-methods.txt` |
| Start-up added in the proof runs, `verify_us=4172` | 54.4 to 54.6 ms in trial boots (54,538 to 54,560 us) and confirmed boots (54,390 to 54,430 us); 53.6 to 53.8 ms with `verify_us=3380` after v3 was installed | `logs/run1.txt` to `run3.txt` |
| Start-up added with two 52.9 kB images | 72.6 ms, 22.4 ms of it image checks | `logs/reset-test.txt` (last lines) |
| CRC-32 check cost | 0.206 us a byte, 16.5 cycles at 80 MHz (2,086 us for two 4.9 kB images; computed) | `logs/reset-methods.txt` |
| Clock, PLL, UART and slot scan | about 0.2 ms (52,271 minus 50,001 minus 2,086 us; computed) | `logs/reset-methods.txt` |

The checks take twice as long in `run*.txt` (4,172 us) as in `reset-methods.txt` (2,086 us) for the same 4.9 kB images. The cause was not checked.

The flash function in RAM: section `.TI.ramfunc`, 96 bytes (hex 0x60), loaded from 0x1C30 and run at 0x20200498 (`logs/ramfunc.txt`).

## Reset tests

All resets used the reset line through the probe (`xds110reset`) unless stated.

| Test | Result | Log |
|---|---|---|
| 28 resets during writes of the 52.9 kB image (seed 1): 14 at a random time up to 0.75 s after the start frame, 4 within 50 ms of it, 10 at 2.15 to 2.19 s after the start frame, around the end frame | A bootable image followed every one: 20 times the old image stayed, 8 times the new one ran. Of the 10 end-frame resets, 2 left the old image. Two plain resets afterwards booted confirmed. | `logs/reset-test.txt` |
| 25 resets at random moments over the whole 2.4 s write, 3 of them in the end frame | A banner followed all 25. | `logs/reset-in-write.txt` |
| 60 resets on the 4.9 kB images, console text kept (`KEEP_CONSOLE=1`) | A banner followed all 60. | `logs/reset-in-write-small-keep.txt` |
| The same 60 with the AM13 reader, which discards console text that arrives while it waits for a frame | 8 of 60 rounds showed no banner; the program counter was inside the application each time. | `logs/reset-in-write-small-no-keep.txt` |
| The 28-reset test on the 4.9 kB images, AM13 reader | 3 of 28 flagged (`no APP banner in 4.5 s`, iterations 9, 16, 27) | `logs/reset-test-first-small-images.txt` |

The end-frame resets land during or just after the end frame's image check: the reset call takes time to return (not measured), so they do not land 0 to 30 ms after the end frame.

## Signed build

Run 2026-12-19 on the same board at 80 MHz, signature LMS with tree height 10 and W=4. "Large" is a 54,256-byte program, 56,768 bytes with its signature.

| What | Value | Log |
|---|---|---|
| Bootloader flash | 9.7 kB (9,888 bytes; limit 12 kB) | `logs/signed/size.txt` |
| Signature check, 5,096-byte program | 104 to 133 ms | `logs/signed/run1.txt` to `run3.txt`, `attack.txt`, `reset-test.txt` |
| Signature check, large image | 250 to 270 ms | `logs/signed/end-step.txt` |
| Large update, whole | 2.570 to 2.585 s in 3 updates, 0.305 to 0.320 s of it from the end frame to the answer | `logs/signed/end-step.txt` |
| Proof run (update, refused flipped bit, frame resent, rollback, resume) | 3 of 3, 0 fails | `logs/signed/run1.txt` to `run3.txt` |
| No signature, another key, a changed program bit, a changed signature bit, a raised version, the other slot | all refused with code 7, the good image kept and running | `logs/signed/attack.txt` |
| Correctly signed, same version or older | refused with code 8 | `logs/signed/attack.txt` |
| 28 resets during an update | a bootable image followed every one | `logs/signed/reset-test.txt` |
| 24 resets spread over the final step | a bootable image followed every one: the old one 14 times, the new one 10 | `logs/signed/end-step.txt` |

In the 28-reset test the resets aimed at the end frame all landed during the signature check, so `host/signed_end.py` was written to spread them over the whole final step. The first three proof runs failed because the confirm log had not been erased (`logs/signed/nmi/`); the README's FAQ has the cause.

## Which reset to use

| Reset | Result | Log |
|---|---|---|
| Reset line, `xds110reset` | 40 of 40 rounds (update, 3.5 s of running, reset, banner) | `logs/reset-hunt-xds110.txt` |
| The application's own software reset | 40 of 40 rounds | `logs/reset-hunt-app.txt` |
| SYSRESETREQ (0x05FA0004) written to AIRCR (0xE000ED0C) over SWD with OpenOCD, core not halted | 3 of 3 single tries restarted; then 4 of 4 hunts ended with no banner after 6, 2, 22 and 6 rounds | `logs/reset-methods.txt`, `logs/reset-hunt-sysresetreq-1.txt` to `-4.txt` |

In the four dead cores the debugger read program counter 0x1712 (the bootloader's default handler), stack pointer 0xFFFFFFD8, link register 0xFFFFFFF9 and r0 0xFFFFFFFF. Suspected: a HardFault taken while the first vector words read as ones. Not checked: the other registers, the flash contents in that state, and what brought the core out of it.

## What changed from the AM13 port

Lines are from `diff` of the two folders.

| What | AM13 port | This port | Why |
|---|---|---|---|
| `host/uu.py`, `proof.py`, `reset_test.py`, `measure.py` | the files | not copied; loaded from `../uart-update-am13/host`, 0 lines changed (`logs/am13-host-sha256.txt`) | same wire protocol |
| `host/mspm0_host.py` | none | new, 113 lines: swaps in this board's reset; with `KEEP_CONSOLE=1` keeps console text | reset |
| `common/uu.h` | 64 lines | 68 lines, 40 changed: sector 2 kB to 1 kB, slot 128 kB to 59 kB, RAM hand-over address, flash map | one 1 kB-sector bank |
| `common/crctab.h` | 46 lines | identical | |
| `bootloader/bl_main.c` | 326 lines | 329 lines, 53 changed (28 added, 25 removed): includes, flash calls (SDK `...FromRAM`, 8-byte words instead of 16-byte chunks), write guard, reset call, cache set-up removed | other flash controller and DriverLib |
| `app/app_main.c` | 94 lines | 109 lines, 43 changed: includes, confirm-record write, optional 48 kB pad for long-update tests | same |
| Linker files | `bl.cmd` 24 lines, `app.cmd.in` 25 lines | none: `build.sh` edits the file SysConfig generates (flash range, RAM end, stack) | the generated file knows this chip |
| `*.syscfg` | 32 lines each | 31 lines each (80 MHz PLL, UC0 on PA10 and PA11 at 921,600 baud) | other chip |
| `build.sh` | 64 lines | 60 lines (Arm Clang flags, SysConfig command line, a map check that no section lands in NONMAIN) | other SDK |
| `flash.sh` | whole-bank erase by DSLite | 11 lines: erases sectors 0 to 0x1FFF only | keeps slots and log across bootloader reflashes |
| Layout | bootloader and log in bank 0, slots in bank 1 | bootloader 8 kB, log 1 kB, two 59 kB slots, one spare sector, all in one bank | no second bank |
| Rule "write only the bank the code does not run from" | yes | "flash commands run from RAM, and the bootloader never writes below slot A" | one bank |
| Reset in the tests | SYSRESETREQ over SWD | the reset line (`xds110reset`) | see Which reset to use |
