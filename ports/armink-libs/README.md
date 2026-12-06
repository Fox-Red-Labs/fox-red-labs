# FlashDB, CmBacktrace and letter-shell on the LP-EM-CC2340R5 and the LP-MSPM0G3519, with their files unchanged

Yes, with one open failure. Three of Armink's embedded libraries, FlashDB (commit `6c722f1`), CmBacktrace (`3be35d9`) and letter-shell (`03432e8`), run unmodified on two boards, the LP-EM-CC2340R5 (CC2340R5) and the LP-MSPM0G3519 (MSPM0G3519): FlashDB lost the key it was updating after a reset cut a write short in 1 of 250 cuts on the CC2340R5 and in 2 of 1,030 on the MSPM0G3519, and the cause is not known. The first board section below is the LP-EM-CC2340R5, the second the LP-MSPM0G3519 (further down).

On the LP-EM-CC2340R5, three of Armink's embedded libraries run together on the LP-EM-CC2340R5 (Cortex-M0+, 48 MHz, 512 kB flash, 36 kB RAM) with no edit to any upstream file: [FlashDB](https://github.com/armink/FlashDB) (Apache-2.0) with 17.7 kB of flash, [CmBacktrace](https://github.com/armink/CmBacktrace) (MIT) with 2.9 kB and [letter-shell](https://github.com/nevermindzzt/letter-shell) (MIT) with 7.1 kB. The whole image is 51.2 kB of flash and 13.1 kB of static RAM plus a 3 kB stack. A Mac drove the board over the console: the FlashDB test passed 9 of 10 checks in run 1 and 10 of 10 in runs 2 and 3, and the backtrace test passed 8 of 8 in each of 3 runs. The one failure was a key-value database that lost its newest counter after a reset cut a write short, 1 time in 250 cuts (see "Problems met"; the cause is not known).

Terms: [vocab](../../docs/vocab.md) and the [LP-EM-CC2340R5 FAQ](../../cc2340r5/FAQ.md). **KVDB** is FlashDB's key-value store and **TSDB** its time-series store; both reach flash through **FAL**, the flash abstraction layer. **GC** is garbage collection: FlashDB erases a sector after moving its live keys. **nRST** is the chip's reset pin, which the debug probe can pulse. 1 kB = 1,024 bytes. Checked 2026-12-05 on macOS with SimpleLink Low Power F3 SDK 9.21.00.36 (driverlib calls only, no radio stack, no RTOS), TI Arm Clang 5.1.1.LTS and UniFlash 9.6.0.

## The line

No example for these libraries was found in the SimpleLink Low Power F3 SDK 9.21.00.36. What existed: TI's driverlib `FlashProgram` and `FlashEraseSector` calls, and the SDK's NVS driver (not used here). What was added: a 68-line FAL flash driver over those calls, user configuration headers, a linker script and startup file that name the symbols CmBacktrace and letter-shell need, and a test application. The verdict is that the libraries build and run as they are; FlashDB lost a key once in 250 cuts at 8-bit write granularity, and that was not reproduced or explained.

## Where things live

| Item | Value |
|---|---|
| Image | 0x00000 up, 51.2 kB |
| Key-value partition | 0x50000 to 0x5FFFF, 64 kB, 32 sectors of 2 kB |
| Time-series partition | 0x60000 to 0x77FFF, 96 kB, 48 sectors of 2 kB |
| Left alone | 0x78000 to 0x7FFFF and the CCFG sector (the stock light image keeps its network data at the top) |
| Flash write unit | FlashDB write granularity 8 bits (whether this flash takes a second program of other bytes inside one word was not tested and no log shows it) |
| Console | UART at 115200 through the probe, letter-shell on it |

## Build

```bash
bash build.sh 8 512 32     # write granularity in bits, key cache entries, sector cache entries
```

The arguments default to 8, 64 and 8 (the library's own cache sizes); the tested image uses 512 and 32 so that a key lookup does not scan a whole 64 kB. Output: `out/armink-g8-c512-s32/armink.out` with `.hex`, `.map` and `size.txt`. Upstream comes from `third-party/flashdb`, `third-party/cmbacktrace` and `third-party/letter-shell` (commits in each `SOURCE.md`, unmodified). The build takes about 90 s.

## Changes to upstream

None to any upstream file. Added: `board/fal_port.c` (the FAL flash driver and erase counters), `board/fal_cfg.h` and `board/fdb_cfg.h` (partition table, FlashDB options), `board/cmb_user_cfg.h` and `board/shell_user_cfg.h`, `board/startup.c` (a copy of TI's start-up file with a hard-fault vector that calls CmBacktrace and then resets), `board/lpf3_armink.cmd` (a copy of TI's linker script that adds `_sstack`, `_estack`, `_stext`, `_etext` and the `shellCommand` section with its start and end symbols), `board/hal.c` (clock, UART transmit enable, microsecond counter) and `app/main.c` (the test commands).

## Run

```bash
"$(python3 ../../tools/frl/toolpath.py dslite)" flash -c ../../cc2340r5/CC2340R5.ccxml -e -f -u out/armink-g8-c512-s32/armink.hex
FRL_PROBE=<your-probe-serial> python3 -I host/flashdb_test.py --run 1 --rounds 8 --log logs/flashdb-run1.log
FRL_PROBE=<your-probe-serial> python3 -I host/cmb_test.py --elf out/armink-g8-c512-s32/armink.out --run 1 --log logs/cmb-run1.log
```

The scripts need TI's OpenOCD (its location: `python3 tools/frl/toolpath.py ti_openocd`): the reset is an nRST pulse through the probe. The chip starts the program about 8 s after the pulse. A FlashDB run takes about 25 minutes, most of it the 50 cut-and-reboot cycles.

## FlashDB results (`host/flashdb_test.py`, 3 runs)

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

The write and overwrite times differ by a factor of 8; why was not isolated. littlefs on the LP-MSPM0G3519 wrote a 4 kB file in 49.9 ms (`ports/littlefs/`). These are different designs on a different chip with 1 kB sectors, 80 MHz and 4 kB writes against 16-byte keys; the figures do not rank either one.

The cut test resets the chip at a random 0.03 to 2.5 s into a loop that writes a record and a counter. Only 4 percent of the loop's time is spent inside a flash call, so most cuts land between calls. Counting the three runs and a 100-cut extra run, 250 cuts gave 1 failure.

## CmBacktrace results (`host/cmb_test.py`, 3 runs of 8 checks)

Each run forces a hard fault three calls deep, takes the printed addresses, runs `arm-none-eabi-addr2line` on the image's ELF file and checks the function names in order. Passed in all 3 runs: write to address 0, unaligned word write, write to an unmapped address, call through a bad pointer (Thumb bit set and clear), an undefined instruction, and a plain call stack with no fault. Integer divide by zero does not trap on this core, so it returns; that is the architecture, and the check counts that as the expected result.

What the library can report on a Cortex-M0+: the registers (R0 to R3, R12, LR, PC, PSR), the stack contents and the call chain recovered from the stack. What it cannot: the cause. The M0+ has no fault status registers, so the cause text the library prints on larger cores is absent; the fault address of a bad store is also not given. The chain also begins at the faulting function, and a call through a bad pointer shows a `??` or an unrelated symbol for the bad target frame.

## Problems met

- For text on the console, the UART transmit has to be enabled by the driver first (`board/hal.c` does it).
- `reset run` and `reset halt` through the probe do not restart the program; an nRST pulse with polling off does, and the host script uses it.
- Key lookups scan the whole partition with the default caches; a key cache of 512 entries and a sector cache of 32 fix it. The default 64 and 8 are not measured here.
- One cut lost the `ctr` key (run 1, cut 18, `logs/flashdb-run1.log`): the database opened with rc 0, held 32 of 32 records and no counter. What is known: `ctr` was the key in flight (the loop writes a record, then `ctr`; 6,382 passes had run, the verify line shows record 6382 present and no `ctr` at all, so `ctr` had been written about 6,000 times before and was not being created). FlashDB's update order for an existing key is: mark the old copy pre-delete, write the new copy, mark the old copy deleted; at start-up a pre-delete copy with a good CRC is written again unless the new copy is already complete (`set_kv`, `del_kv`, `move_kv` and `check_and_recovery_kv_cb` in `fdb_kvdb.c`). So after a cut in the middle the key should read as the old value (6,381) or the new one (6,382); a key that is gone means neither copy was usable at start-up, which is not the documented loss of the write in flight. What is not known: why. The flash contents were not kept, and the 100-cut hunt that followed (`logs/cut-hunt.txt`, `logs/cut-hunt-stdout.txt`, 12 lines each, one line every 10 cuts) did not repeat it. `logs/flash-hexd.txt` is the programmer's log of loading the image, not a memory dump. One cause that fits and was not tested: at 8-bit granularity each status step programs one byte of a word that already holds other bytes, and if this flash keeps an error-correcting code per word, a second program of the word can leave it unreadable. The LP-MSPM0G3519 section below ran at 64 bits, where no word is programmed twice, and says what that does and does not show.
- 32 and 64-bit granularity were not tried on the LP-EM-CC2340R5.


## LP-MSPM0G3519: the same three libraries at 64-bit write granularity

Checked 2026-12-05 on one LP-MSPM0G3519 (Cortex-M0+, 80 MHz, 512 kB flash in two banks, 128 kB RAM) with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, xPack OpenOCD 0.12.0-7 and DriverLib flash calls only (no RTOS). The libraries are the same upstream commits and are not edited. The flash keeps an error-correcting code (ECC) for every 64-bit word, so FlashDB runs at 64-bit write granularity here: each status step takes a word of its own, and no word is programmed twice between erases. (The CC2340R5 run above used 8.)

**Result.** FlashDB passed 10 of 10 checks in each of 3 runs (`logs/g3519-flashdb-run1.log` to `run3.log`), CmBacktrace passed 8 of 8 in each of 3 runs (`logs/g3519-cmb-run1.log` to `run3.log`), and a hunt of 1,030 cuts (`logs/g3519-cut-hunt-part1.txt` to `part3.txt`) found 2 bad cases: in each, the key that was being updated was gone after the next boot. The image is 43.3 kB of flash and 11.9 kB of static RAM plus a 3 kB stack.

### Where things live

| Item | Value |
|---|---|
| Image | 0x00000 up, 43.3 kB of code and constants (`out/g3519-g64-c512-s32/size.txt`); the hunt build adds a 424-byte cut injector (43.7 kB) |
| Key-value partition | 0x40000 to 0x5FFFF, 128 kB, 128 sectors of 1 kB |
| Time-series partition | 0x60000 to 0x7FFFF, 128 kB, 128 sectors of 1 kB |
| Flash layer | `board/lp-mspm0g3519/fal_port.c`: DriverLib `FlashCTL` program (one 64-bit word with ECC generated) and sector erase; it refuses every address outside the two partitions |
| Console | UART0 on PA10 and PA11 at 115200 through the probe, letter-shell on it |
| Libraries' flash | FlashDB with FAL 19.2 kB, CmBacktrace 2.9 kB, letter-shell 7.1 kB (object sizes from the build) |

```bash
bash build-g3519.sh 64 512 32     # write granularity in bits, key cache entries, sector cache entries; build only
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/flashdb_test.py --run 1 --rounds 4 --log logs/g3519-flashdb-run1.log
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/cmb_test.py --elf out/g3519-g64-c512-s32/armink.out --run 1 --log logs/g3519-cmb-run1.log
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/g3519_hunt.py --elf out/g3519-g64-c512-s32/armink.out --cuts 180 --resume --log logs/g3519-cut-hunt-part3.txt
```

The image is flashed with `tools/frl/frl.py flash --board mspm0g3519`. The scripts need xPack OpenOCD for the reset and the debug-port reads.

### FlashDB results (`host/flashdb_test.py`, 3 runs of 10 checks)

| Check | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| A. 500 keys written, chip reset, all 500 read back | pass | pass | pass |
| B. overwrite until GC has run 10 or more times (151 GC runs, 2,000 overwrites), every value checked after every round | pass | pass | pass |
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

The GC pause is 44 times the CC2340R5's 9.6 ms. A sector erase alone is 2.6 ms here (`erase_us` over 20 erases in a loop run) and the program calls take under 1 percent of the loop's time, so most of the pause is FlashDB scanning and moving in 64-bit steps, not the flash. It was not taken apart further.

**Time-series partition.** The partition holds a ring of 1,662 records of this size, not 2,000: FlashDB erases the oldest sector when it is full. In every run the 2,000-record fill erased 26 sectors, and the whole-range query returned 1,662 records from timestamp 3,390 to 20,000, in order, every record intact. 64-bit granularity makes each record's index entry larger than at 8 bits, so fewer records fit in 128 kB. The check requires an unbroken run of records ending at the last timestamp, every record right, and missing records only when the fill erased a sector.

**Console after a reset.** The first characters typed right after a reset can be lost while the shell is still printing its start-up banner. The host sends an empty line until a prompt returns, and repeats a command when its echo does not come back or the shell says "Command not Found", counting each repeat in the log (1 to 3 per run, always the first command after a reset). Where the characters are lost was not found (the board's receive ring or the probe's serial bridge). A cut case passes only when every key reads right: all of `r00` to `r31` present and holding the newest value at or below the newest sequence number seen (the one record in flight may still hold its previous value), `ctr` present and equal to the newest number or one less. A key that is gone, or any other value, fails the cut.

Check B runs 4 rounds (2,000 overwrites); it still runs GC 151 times and checks every value every round.

### Cut hunt (`host/g3519_hunt.py`, `logs/g3519-cut-hunt-part1.txt` to `part3.txt`)

One script, run in three parts (110, 740 and 180 cuts; `--resume` carries on from the board's state), 1,030 cuts that came back with a verdict at about 5 to 7 seconds a cut, 2.5 hours in all. Resets are aimed by the firmware, not by polling the flash controller from the host: each host poll takes 28 ms and the flash windows last milliseconds, so polling almost never lands in one. Every cut logs the in-flight key and pass number, the flash call that was active, the state of the flash command the firmware started, and the state of all 33 keys after the next boot (`KEYS` lines: `ctr` first, then `r00` to `r31`; `-` means the key is gone). `host/hunt_stats.py` adds the counts up.

| What was counted | Cuts |
|---|---|
| Came back with a verdict | 1,030 (3 more, cuts 740 to 742 of part 2, had none: the debug-port harness stalled, then recovered; the board was checked clean afterwards) |
| Verdict ok (every key present, newest value rule above) | 1,028 |
| Bad: key gone | 2 (cuts 34 and 52 of part 3) |
| Kind: reset at a random time / firmware reset after a flash program started / after an erase started | 304 / 411 / 315 (213 of the erase cuts never reached the erase before the wait ran out, so the reset came with no flash call active) |
| Flash call active at the reset, from the in-flight marker | program 413, erase 102, none 514, not read 1 |
| Key in flight | a record key 478, `ctr` 490, none 61, not read 1 |
| Injected command still running at the reset (status 0x4) | 91 (43 program, 48 erase); 421 had finished (status 0x3) |
| Hard fault or NMI at boot | 0 |

Every cut read the whole 128 kB partition (131,072 bytes (128 kB)) through the debug port before any boot code ran; for the 2 bad cuts the dump is kept (`logs/g3519-cutfail-1332317-34-before-boot.bin` and `-52-`).

**The two bad cases.** In both, the cut came while the flash call was a program (the command had finished, status 0x3), as FlashDB updated a key: the update marks the old record "about to be deleted", writes the new one, then marks the old one deleted. Cut 34 (key `r05`, pass 13,477): the new record had only its first status word written, 17 words after an erase of sector 3. Cut 52 (key `r12`, pass 13,740): the reset came 5 words after the erase of sector 0, before any record was written there. In the pre-boot dump the old record of the key is still intact and marked "about to be deleted" (status step 4) in both, and no newer record exists. FlashDB's boot check should move such a record to new space (`check_and_recovery_kv_cb` in `third-party/flashdb/src/fdb_kvdb.c`), and the database opened with rc 0, but the key was gone afterwards (31 records, `stale=1`). The dumps were not replayed through the library off the board, so it is not known whether it is the library's recovery order, a garbage-collect step that fires first, or this port's 64-bit flash layer. The other 1,028 cuts, including all 91 where the injected command was still running at the reset, recovered every key.

The hunt did not touch the CC2340R5, so this does not say that board's `ctr` loss had the same cause; it is the same kind of failure (the key being updated vanishes after a reset during the update), and it happens here about 2 times in 1,000.

### CmBacktrace results (`host/cmb_test.py`, 3 runs of 8 checks)

8 of 8 in each of 3 runs. Six forced faults give a hard fault whose printed addresses, run through `arm-none-eabi-addr2line` on the image's ELF file, name the three nested functions in order: unaligned word write, write to an unmapped address, call through a bad pointer (Thumb bit set and clear), undefined instruction; a plain call stack with no fault passes too. Two of the 8 checks end with the core returning and no fault:

- Integer divide by zero returns, as on the CC2340R5. The compiler's divide helper `__aeabi_uidiv` tests for a zero divisor and branches to `__aeabi_idiv0`, which in this library is a single `bx lr` (`logs/g3519-div-disasm.txt`), so the quotient is 0 and nothing traps. The core has no divide instruction and no divide trap: the CMSIS header for this core (`core_cm0plus.h`) defines only the `UNALIGN_TRP` and `STKALIGN` bits in the configuration and control register, where the Armv7-M header (`core_cm3.h`) also defines `DIV_0_TRP`. The Armv6-M Architecture Reference Manual section for the absence of a divide trap is not cited.
- A store to address 0 returns here and faults on the CC2340R5. Address 0 is main flash on this chip and a store to it is dropped without a bus fault, so the check for this board expects a return (the logs show it in all 3 runs).

Same limits as on the CC2340R5: the registers and the call chain from the stack, no cause text (no fault status registers on a Cortex-M0+), no fault address.

### What this hunt shows about the CC2340R5 loss, and what it does not

It shows that FlashDB at 64-bit granularity on this chip recovered 1,028 of 1,030 resets that landed in or near flash writes and erases, and that 2 lost the key being updated. That is a loss in this port, not only on the CC2340R5, with the evidence kept. It does not show why the CC2340R5 lost `ctr` once: that chip has a different flash and a different write granularity (8 bits, each status step programming one byte of a word that holds other bytes), so this result neither reproduces nor clears the 8-bit case. The one comparison that would settle it is the same hunt on the LP-EM-CC2340R5 at 64 or 32-bit granularity, and the same hunt at 8 bits with the partition read before the next boot (the hunt script reads the partition through the debug port, which the CC2340R5 target file in the earlier scripts does not set up).

### What a cut is here

A cut is a reset with the supply up, not a power cut: the voltage never falls, so a brown-out during a program or erase pulse, which can leave a word that reads wrongly, is not tested. Three kinds of cut were made: (a) a system reset requested through the debug port at a random time into the write loop, with the core held at the reset vector so the marker and the whole partition could be read before any boot code ran; (b) a reset that the firmware requests itself a chosen number of microseconds after starting a flash word program (0 to 200 us); (c) the same after starting a sector erase (0 to 2.5 ms). In (b) and (c) the firmware records the flash controller's status just before the reset and then waits at the top of `main`, before the database is opened, until the host has read the marker, that status and the partition. The three functional runs and the CmBacktrace runs reset with the probe's nRST pin; that clears the RAM that holds the in-flight marker and leaves the debug port unusable for reads right afterwards, so the hunt does not use it. The board now holds the hunt build (43.7 kB, with the `kvinj` command and the wait at the top of `main`), which behaves like the build measured above until `kvinj` is used.

### The board's tick

See `../canopennode/README.md`: the oscillator that drives the 1 ms tick runs 0.56 percent fast with its frequency correction loop off; nothing in these tests depends on it, because FlashDB's timestamps here are counts supplied by the test.

## Would upstream take it

The FAL driver and startup changes are board code, not library fixes; a short example in FlashDB's `port/fal` folder would be plausible, but the failing recovery cases (a key lost after a reset during its update: 2 of 1,030 cuts on the LP-MSPM0G3519, and the CC2340R5 `ctr` loss once) should be understood first.
