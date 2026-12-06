# FlashDB, CmBacktrace and letter-shell on the LP-EM-CC2340R5 and the LP-MSPM0G3519, with their files unchanged

Partly. FlashDB (commit `6c722f1`), CmBacktrace (`3be35d9`) and letter-shell (`03432e8`), three of Armink's embedded libraries, build and run unmodified on the LP-EM-CC2340R5 (CC2340R5) and the LP-MSPM0G3519 (MSPM0G3519). CmBacktrace passed 8 of 8 checks in each of 3 runs on both. FlashDB passed its other checks, but a reset that cut a write short lost the key being updated: in 1 of 250 cuts on the CC2340R5 (8-bit writes) and 2 of 1,030 on the MSPM0G3519 (64-bit writes). The cause is open on both. The images are 51.2 kB and 43.3 kB of flash.

## Contents

- [Terms and shared facts](#terms-and-shared-facts)
- [Changes to upstream](#changes-to-upstream)
- [FlashDB, CmBacktrace and letter-shell on the LP-EM-CC2340R5](#flashdb-cmbacktrace-and-letter-shell-on-the-lp-em-cc2340r5)
- [FlashDB, CmBacktrace and letter-shell on the LP-MSPM0G3519](#flashdb-cmbacktrace-and-letter-shell-on-the-lp-mspm0g3519)
- [If it does not work](#if-it-does-not-work)

## Terms and shared facts

Terms: [vocab](../../docs/vocab.md) and the [LP-EM-CC2340R5 FAQ](../../cc2340r5/FAQ.md). **KVDB** is FlashDB's key-value store and **TSDB** its time-series store; both reach flash through **FAL**, the flash abstraction layer. **GC** is garbage collection: FlashDB erases a sector after moving its live keys. **ECC** is the error-correcting code a flash can keep for every word. **Write granularity** is the unit FlashDB programs at once (8 or 64 bits here). **Key cache** and **sector cache** are RAM lookup tables that keep a key lookup from scanning the whole partition. **CCFG** is the CC2340R5's configuration sector. **nRST** is the chip's reset pin. **rc 0** is FlashDB's open call returning success, **pre-delete** is the status an old key copy gets while its replacement is written, and `stale=1` counts keys that are missing or hold an old value. The **Thumb bit** is the lowest bit of a code address; `addr2line` turns an address into a function name and prints `??` when it finds none. 1 kB = 1,024 bytes.

Upstream: [FlashDB](https://github.com/armink/FlashDB) (Apache-2.0), [CmBacktrace](https://github.com/armink/CmBacktrace) (MIT) and [letter-shell](https://github.com/nevermindzzt/letter-shell) (MIT), pinned in `third-party/` (each has a `SOURCE.md`). No example for them was found in either SDK.

Run every command from `ports/armink-libs`. The host scripts need the probe's serial number in `FRL_PROBE` (they exit with a message without it), plus an OpenOCD for the reset: TI's for the CC2340R5 (folder in `TI_OCD`, default `~/ti/ti-openocd`) and xPack 0.12.0-7 for the MSPM0G3519 (folder in `OCD`, default `~/xpack-openocd-0.12.0-7`).

## Changes to upstream

None to any upstream file. Added: a FAL flash driver over TI's flash calls (`board/fal_port.c`, and `board/lp-mspm0g3519/fal_port.c` for the other board), configuration headers (`fal_cfg.h`, `fdb_cfg.h`, `cmb_user_cfg.h`, `shell_user_cfg.h`), `board/startup.c` (TI's start-up file with a hard-fault vector that calls CmBacktrace, then resets), `board/lpf3_armink.cmd` (TI's linker script plus the symbols CmBacktrace and letter-shell need), `board/hal.c` (clock, UART transmit enable, microsecond counter) and `app/main.c` (the test commands).

## FlashDB, CmBacktrace and letter-shell on the LP-EM-CC2340R5

Checked 2026-12-05 on macOS with SimpleLink Low Power F3 SDK 9.21.00.36 (driverlib only, no RTOS), TI Arm Clang 5.1.1.LTS and UniFlash 9.6.0. Cortex-M0+ at 48 MHz, 512 kB flash, 36 kB RAM. FlashDB takes 17.7 kB of flash, CmBacktrace 2.9 kB and letter-shell 7.1 kB. The whole image is 51.2 kB of flash and 13.1 kB of static RAM plus a 3 kB stack. A Mac drove the board over the console. FlashDB passed 9 of 10 checks in run 1 and 10 of 10 in runs 2 and 3; the backtrace test passed 8 of 8 in each of 3 runs.

| Item | Value |
|---|---|
| Image | 0x00000 up, 51.2 kB |
| Key-value partition | 0x50000 to 0x5FFFF, 64 kB, 32 sectors of 2 kB |
| Time-series partition | 0x60000 to 0x77FFF, 96 kB, 48 sectors of 2 kB |
| Left alone | 0x78000 to 0x7FFFF and the CCFG sector |
| Write granularity | 8 bits (whether this flash takes a second program of other bytes inside one word was not tested and no log shows it); 32 and 64 bits not tried |
| Console | UART at 115200 through the probe, letter-shell on it |

```bash
bash build.sh 8 512 32     # write granularity in bits, key cache entries, sector cache entries
"$(python3 ../../tools/frl/toolpath.py dslite)" flash -c ../../cc2340r5/CC2340R5.ccxml -e -f -u out/armink-g8-c512-s32/armink.hex
FRL_PROBE=<probe serial> python3 -I host/flashdb_test.py --run 1 --rounds 8 --log logs/flashdb-run1.log
FRL_PROBE=<probe serial> python3 -I host/cmb_test.py --elf out/armink-g8-c512-s32/armink.out --run 1 --log logs/cmb-run1.log
```

The build arguments default to 8, 64 and 8 (the library's own cache sizes, not measured here); the tested image uses 512 and 32 so that a key lookup does not scan a whole 64 kB. Output is `out/armink-g8-c512-s32/armink.out` with `.hex`, `.map` and `size.txt`; the build takes about 90 s. The reset is an nRST pulse through the probe, and the chip starts the program about 8 s later. A FlashDB run takes about 25 minutes, most of it the 50 cut-and-reboot cycles.

### FlashDB on the LP-EM-CC2340R5: results (`host/flashdb_test.py`, 3 runs)

| Check | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| A. 500 keys written, chip reset, all 500 read back | pass | pass | pass |
| B. overwrite until GC has run 10 or more times, values checked every round | 85 GC runs, pass | 85, pass | 85, pass |
| C. 50 cuts at random delays, database opens clean, only the last write may be missing | 49 of 50 | 50 of 50 | 50 of 50 |
| D. 2,000 time-series records, range query, reset, same query | pass | pass | pass |

Numbers (run 2; runs 1 and 3 within 2 percent):

| Measure | Value | Method |
|---|---|---|
| Write a new 16-byte-value key | 20.3 ms median, 38.4 ms max | 500 writes, microsecond counter around each call |
| Overwrite a key | 2.5 ms mean | 4,000 overwrites in phase B, GC included |
| Read a key | 188 us median | 500 reads after a reset |
| GC pause | 9.6 ms median, 10.0 ms max | one sector erase plus moves |
| Database open | 28 to 280 ms, median 161 ms | 50 reboots; grows with what is stored |
| Append a time-series record | 318 us mean, 841 us max | 2,000 appends |
| Time-range query, 701 of 2,000 records | 10.2 ms count, 15.5 ms iterate | before and after a reset |
| Erases per key-value sector after 4,000 overwrites | 2 to 3 | all 32 sectors, even wear |

The write and overwrite times differ by a factor of 8; why was not isolated. For scale, littlefs on the LP-MSPM0G3519 wrote a 4 kB file in a median 55.0 ms (`ports/littlefs/`); that is a different design on a different chip, so the figures do not rank either one.

The cut test resets the chip (the supply stays up) at a random 0.03 to 2.5 s into a loop that writes a record and a counter. Only 4 percent of the loop's time is spent inside a flash call, so most cuts land between calls. Counting the three runs (150 cuts) and the first 100 cuts of an extra run (stopped by hand after cut 110, all clean; `logs/cut-hunt.txt` and `logs/cut-hunt-stdout.txt` hold one line per 10 cuts), 250 cuts gave 1 failure.

### FlashDB on the LP-EM-CC2340R5: the key lost in one cut

What happened: one cut lost the `ctr` key (run 1, cut 18, `logs/flashdb-run1.log`). The database opened with rc 0 and held 32 of 32 records but no counter. The loop writes a record, then `ctr`; 6,382 passes had run and `ctr` had been written about 6,000 times before, so it was not being created.

What the code should do: for an existing key FlashDB marks the old copy pre-delete, writes the new copy, then marks the old copy deleted. At start-up a pre-delete copy with a good CRC is written again unless the new copy is complete (`check_and_recovery_kv_cb` in `fdb_kvdb.c`). So after a cut the key should read as the old value (6,381) or the new one (6,382); a key that is gone is not the documented loss of the write in flight.

What is not known: why. The flash contents were not kept, and the extra cut run did not repeat it. `logs/flash-hexd.txt` is the programmer's log of loading the image, not a memory dump.

What was not tested: at 8-bit granularity each status step programs one byte of a word that already holds other bytes, and if this flash keeps an ECC per word, a second program of the word can leave it unreadable. That cause fits and was not checked.

### CmBacktrace on the LP-EM-CC2340R5: results (`host/cmb_test.py`, 3 runs of 8 checks)

Each run forces a hard fault three calls deep, takes the printed addresses, runs `arm-none-eabi-addr2line` on the image's ELF file and checks the function names in order. Passed in all 3 runs: write to address 0, unaligned word write, write to an unmapped address, call through a bad pointer (Thumb bit set and clear), an undefined instruction, and a plain call stack with no fault. Integer divide by zero does not trap on this core, so it returns, and the check counts that as the expected result.

The library reports the registers (R0 to R3, R12, LR, PC, PSR), the stack contents and the call chain recovered from the stack. It cannot report the cause (the M0+ has no fault status registers, so the cause text printed on larger cores is absent) or the fault address of a bad store. A call through a bad pointer shows a `??` or an unrelated symbol for the bad target frame.

## FlashDB, CmBacktrace and letter-shell on the LP-MSPM0G3519

Checked 2026-12-05 on one LP-MSPM0G3519 (Cortex-M0+, 80 MHz, 512 kB flash in two banks, 128 kB RAM) with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, xPack OpenOCD 0.12.0-7 and DriverLib flash calls only (no RTOS). The flash keeps an ECC for every 64-bit word, so FlashDB runs at 64-bit write granularity here: each status step takes a word of its own, and no word is programmed twice between erases.

FlashDB passed 10 of 10 checks in each of 3 runs (`logs/g3519-flashdb-run1.log` to `run3.log`), CmBacktrace 8 of 8 in each of 3 runs (`logs/g3519-cmb-run1.log` to `run3.log`), and a hunt of 1,030 cuts (`logs/g3519-cut-hunt-part1.txt` to `part3.txt`) found 2 bad cases in which the key being updated was gone after the next boot. The image is 43.3 kB of flash and 11.9 kB of static RAM plus a 3 kB stack.

| Item | Value |
|---|---|
| Image | 0x00000 up, 43.3 kB of code and constants (`out/g3519-g64-c512-s32/size.txt`). The hunt build (43.7 kB) adds a 424-byte cut injector (`kvinj`) and a wait at the top of `main`, and otherwise behaves the same |
| Key-value partition | 0x40000 to 0x5FFFF, 128 kB, 128 sectors of 1 kB |
| Time-series partition | 0x60000 to 0x7FFFF, 128 kB, 128 sectors of 1 kB |
| Flash layer | `board/lp-mspm0g3519/fal_port.c`: DriverLib `FlashCTL` program (one 64-bit word with ECC generated) and sector erase; it refuses every address outside the two partitions |
| Console | UART0 on PA10 and PA11 at 115200 through the probe, letter-shell on it |
| Libraries' flash | FlashDB with FAL 19.2 kB, CmBacktrace 2.9 kB, letter-shell 7.1 kB (object sizes from the build) |

```bash
bash build-g3519.sh 64 512 32     # write granularity in bits, key cache entries, sector cache entries; build only
python3 ../../tools/frl/frl.py flash --board mspm0g3519 --image <image>   # the .out or .hex from the build
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/flashdb_test.py --run 1 --rounds 4 --log logs/g3519-flashdb-run1.log
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/cmb_test.py --elf out/g3519-g64-c512-s32/armink.out --run 1 --log logs/g3519-cmb-run1.log
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/g3519_hunt.py --elf out/g3519-g64-c512-s32/armink.out --cuts 180 --resume --log logs/g3519-cut-hunt-part3.txt
```

### FlashDB on the LP-MSPM0G3519: results (`host/flashdb_test.py`, 3 runs of 10 checks)

| Check | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| A. 500 keys written, chip reset, all 500 read back | pass | pass | pass |
| B. overwrite until GC has run 10 or more times (4 rounds, 151 GC runs, 2,000 overwrites), every value checked | pass | pass | pass |
| C. 50 cuts at random delays, database opens clean, only the last write may be missing | 50 of 50 | 50 of 50 | 50 of 50 |
| D. 2,000 time-series records, whole-range query, 5,000 to 12,000 range query (701 records), reset, same query | pass | pass | pass |

| Measure | Value | Method |
|---|---|---|
| Write a new 16-byte-value key | 25.6 ms median, 105 ms max | 500 writes, microsecond counter around each call |
| Overwrite a key | 165 ms mean | 2,000 overwrites in check B, GC included |
| Read a key | 138 us median | 500 reads after a reset |
| GC pause | 419 ms median, 419 ms max | 151 sector erases; each pause is one erase plus the moves it needs |
| Database open | 37 to 440 ms, median 185 ms | 50 reboots per run; grows with what is stored |
| Append a time-series record | 499 us mean, 3.8 ms max | 2,000 appends |
| Time-range query, 701 of 1,662 records | 12.2 ms count, 15.5 ms iterate | before and after a reset |
| Erases per key-value sector after 2,000 overwrites | 1 to 2 | all 128 sectors |

The GC pause is 44 times the CC2340R5's 9.6 ms. A sector erase alone took 2.6 ms (20 erases in a loop run; that log was not saved) and program calls take under 1 percent of the loop's time, so most of the pause is probably FlashDB scanning and moving in 64-bit steps. It was not taken apart further.

The time-series partition holds a ring of 1,662 records of this size, not 2,000, because 64-bit granularity makes each index entry larger and FlashDB erases the oldest sector when full. In every run the fill erased 26 sectors, and the whole-range query returned 1,662 records from timestamp 3,390 to 20,000, in order, every record intact.

The first characters typed right after a reset can be lost while the shell prints its banner. The host sends an empty line until a prompt returns, and repeats a command when its echo does not come back or the shell says "Command not Found" (1 to 3 repeats per run, always the first command after a reset, counted in the log). Where they are lost was not found (the board's receive ring or the probe's serial bridge).

### FlashDB on the LP-MSPM0G3519: the cut hunt (`host/g3519_hunt.py`, `logs/g3519-cut-hunt-part1.txt` to `part3.txt`)

A cut is a reset with the supply up, not a power cut: the voltage never falls, so a brown-out during a program or erase pulse is not tested. Three kinds were made: (a) a system reset requested through the debug port at a random time into the write loop; (b) a reset the firmware requests itself 0 to 200 us after starting a flash word program; (c) the same 0 to 2.5 ms after starting a sector erase. After each cut the core is held at the reset vector, and in (b) and (c) the firmware waits at the top of `main`, before the database opens, until the host has read the in-flight marker, the flash controller's status and the whole partition. The nRST pin the functional runs use clears the marker RAM and leaves the debug port unreadable, so the hunt does not use it.

One script, run in three parts (110, 740 and 180 cuts; `--resume` carries on from the board's state): 1,030 cuts came back with a verdict, at about 5 to 7 seconds a cut. The firmware aims the resets: a host poll takes 28 ms and the flash windows last milliseconds, so polling almost never lands in one. Every cut logs the in-flight key, the flash call that was active, the flash command's state, and all 33 keys after the next boot (`KEYS` lines: `ctr`, then `r00` to `r31`; `-` means gone). A cut passes only when every `r00` to `r31` is present at the newest value or the one before it (the record in flight may keep its previous value) and `ctr` equals the newest number or one less. `host/hunt_stats.py` adds the counts up.

| What was counted | Cuts |
|---|---|
| Came back with a verdict | 1,030 (3 more, cuts 740 to 742 of part 2, had none: the debug-port harness stalled; the board was checked clean afterwards) |
| Verdict ok | 1,028 |
| Bad: key gone | 2 (cuts 34 and 52 of part 3) |
| Kind: reset at a random time / firmware reset after a flash program started / after an erase started | 304 / 411 / 315 (213 of the erase cuts never reached the erase before the wait ran out, so the reset came with no flash call active) |
| Flash call active at the reset, from the in-flight marker | program 413, erase 102, none 514, not read 1 |
| Key in flight | a record key 478, `ctr` 490, none 61, not read 1 |
| Injected command still running at the reset (status 0x4) | 91 (43 program, 48 erase); 421 had finished (status 0x3) |
| Hard fault or NMI at boot | 0 |

For the 2 bad cuts the pre-boot partition dump is kept (`logs/g3519-cutfail-1332317-34-before-boot.bin` and `-52-`).

In both bad cases the cut came during a program that had finished (status 0x3), as FlashDB updated a key. Cut 34 (key `r05`, pass 13,477): the new record had only its first status word written, 17 words after an erase of sector 3. Cut 52 (key `r12`, pass 13,740): the reset came 5 words after the erase of sector 0, before any record was written there. In the pre-boot dump the old record of the key is still intact and marked "about to be deleted" (status step 4) in both, and no newer record exists. FlashDB's boot check should move such a record to new space (`check_and_recovery_kv_cb` in `third-party/flashdb/src/fdb_kvdb.c`), and the database opened with rc 0, but the key was gone afterwards (31 records, `stale=1`). The dumps were not replayed through the library off the board, so the cause (the library's recovery order, a garbage-collect step that fires first, or this port's flash layer) is not known. The other 1,028 cuts, including all 91 where the injected command was still running at the reset, recovered every key.

What this shows about the CC2340R5 loss: FlashDB at 64-bit granularity on this chip recovered 1,028 of 1,030 resets that landed in or near flash writes and erases, and 2 lost the key being updated. The loss also happens on this chip. It does not show why the CC2340R5 lost `ctr` once: that chip has a different flash and 8-bit granularity, so this result neither reproduces nor clears that case, and the hunt never ran on it. The same hunt on the CC2340R5 at 64 or 32 bits, and at 8 bits with the partition read before the next boot, would settle it (the CC2340R5 target file in the earlier scripts does not set up the debug-port reads the hunt uses). Whether FlashDB survives a real power loss was not tested.

### CmBacktrace on the LP-MSPM0G3519: results (`host/cmb_test.py`, 3 runs of 8 checks)

8 of 8 in each of 3 runs, checked the same way: six forced faults (unaligned word write, write to an unmapped address, call through a bad pointer with the Thumb bit set and clear, undefined instruction) name the three nested functions in order, and a plain call stack with no fault passes too. Two of the 8 checks end with the core returning and no fault:

- Integer divide by zero returns, as on the CC2340R5. The compiler's divide helper `__aeabi_uidiv` tests for a zero divisor and branches to `__aeabi_idiv0`, which in this library is a single `bx lr` (`logs/g3519-div-disasm.txt`), so the quotient is 0 and nothing traps. The core has no divide trap: the CMSIS header for it (`core_cm0plus.h`) defines no `DIV_0_TRP` bit, where the Armv7-M header (`core_cm3.h`) does.
- A store to address 0 returns here and faults on the CC2340R5. Address 0 is main flash on this chip and a store to it is dropped without a bus fault, so the check for this board expects a return (the logs show it in all 3 runs).

Same limits as on the CC2340R5. The oscillator that drives the 1 ms tick runs 0.56 percent fast with its frequency correction loop off (`../canopennode/README.md`); nothing here depends on it, because FlashDB's timestamps are counts supplied by the test.

## If it does not work

### The console prints nothing
**Setup or handling.** The driver must enable UART transmit first; `board/hal.c` does.

### `reset run` or `reset halt` through the probe does not restart the program
**Tool or docs.** Seen on the CC2340R5 through the probe; the cause was not traced. An nRST pulse with polling off restarts it, and the host script uses that.

### FlashDB key lookups scan the whole partition and are slow
**Setup or handling.** FlashDB's default caches (64 key entries, 8 sector entries) leave a lookup scanning the partition. Build with `bash build.sh 8 512 32`.

### FlashDB key missing after a reset (`ctr` not found, or `stale=1`)
**Unknown.** Seen once on the CC2340R5 at 8-bit granularity (suspected: the second program of a word with ECC; not tested) and twice on the MSPM0G3519 at 64-bit granularity (cause open). Nothing in this port fixes it.

### letter-shell prints `Command not Found` after a reset
**Unknown.** The first characters after a reset can be lost while the shell prints its banner. Send an empty line until the prompt returns and repeat the command, as `host/` does.

### The host scripts exit asking for `FRL_PROBE`
**Setup or handling.** Set `FRL_PROBE` to your probe's serial number, and `TI_OCD` or `OCD` if the OpenOCD folder is not at the default.

### Which FlashDB write granularity do I set?
8 bits was run on the CC2340R5 and 64 bits on the MSPM0G3519 (its flash has an ECC per 64-bit word). 32 and 64 bits were not tried on the CC2340R5.

Not submitted upstream.
