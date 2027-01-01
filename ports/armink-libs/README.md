# FlashDB, CmBacktrace and letter-shell on the LP-EM-CC2340R5 and the LP-MSPM0G3519, with their files unchanged

Partly. FlashDB (commit `6c722f1`), CmBacktrace (`3be35d9`) and letter-shell (`03432e8`), three of Armink's embedded libraries, build and run unmodified on the LP-EM-CC2340R5 (CC2340R5) and the LP-MSPM0G3519 (MSPM0G3519). CmBacktrace passed 8 of 8 checks in each of 3 runs on both. FlashDB passed its other checks, but a reset that cut a write short lost the key being updated: in 1 of 250 cuts on the CC2340R5 (8-bit writes) and 2 of 1,030 on the MSPM0G3519 (64-bit writes). On the MSPM0G3519 the two kept flash dumps lose the same key when the unmodified library opens them on a Mac, so the loss is not this port's flash layer; on the CC2340R5 no dump was kept and the cause is open. The images are 51.2 kB and 43.3 kB of flash.

Contents: [Results at a glance](#results-at-a-glance), [Build and run](#lp-em-cc2340r5-build-and-run), [If it does not work](#if-it-does-not-work), FlashDB detail, CmBacktrace detail.

## Contents

- [Results at a glance](#results-at-a-glance)
- [Terms and shared facts](#terms-and-shared-facts)
- [Changes to upstream](#changes-to-upstream)
- [LP-EM-CC2340R5: build and run](#lp-em-cc2340r5-build-and-run)
- [LP-MSPM0G3519: build and run](#lp-mspm0g3519-build-and-run)
- [If it does not work](#if-it-does-not-work)
- Detail files: FLASHDB.md (results, timings, the cut hunt), CMBACKTRACE.md (the forced-fault checks)

## Results at a glance

| | LP-EM-CC2340R5 | LP-MSPM0G3519 |
|---|---|---|
| Image | 51.2 kB flash, 13.1 kB static RAM plus a 3 kB stack | 43.3 kB flash, 11.9 kB static RAM plus a 3 kB stack |
| FlashDB checks (3 runs) | 9 of 10 in run 1 (one cut lost `ctr`), 10 of 10 in runs 2 and 3 | 10 of 10 in each run |
| Write a new key, median | 20.3 ms | 25.6 ms |
| Garbage collection pause, median | 9.6 ms | 419 ms |
| CmBacktrace (3 runs) | 8 of 8 each | 8 of 8 each |
| Cuts that lost the key in flight | 1 of 250 | 2 of 1,030 |

Full tables, methods and limits: FlashDB and CmBacktrace. The timings of the two chips are not a ranking: the flash, the write unit and the clock all differ.

## Terms and shared facts

Terms: [vocab](../../docs/vocab.md) and the [LP-EM-CC2340R5 FAQ](../../cc2340r5/FAQ.md). **KVDB** is FlashDB's key-value store and **TSDB** its time-series store; both reach flash through **FAL**, the flash abstraction layer. **GC** is garbage collection, **ECC** the error-correcting code a flash can keep for every word, and **write granularity** the unit FlashDB programs at once (8 or 64 bits here). **Key cache** and **sector cache** are RAM lookup tables that keep a key lookup from scanning the whole partition. **CCFG** is the CC2340R5's configuration sector and **nRST** its reset pin. `stale=1` counts keys that are missing or hold an old value. 1 kB = 1,024 bytes.

Upstream: [FlashDB](https://github.com/armink/FlashDB) (Apache-2.0), [CmBacktrace](https://github.com/armink/CmBacktrace) (MIT) and [letter-shell](https://github.com/nevermindzzt/letter-shell) (MIT), pinned in `third-party/` (each has a `SOURCE.md`). No example for them was found in either SDK.

Run every command from `ports/armink-libs`. The host scripts need the probe's serial number in `FRL_PROBE` (they exit with a message without it), plus an OpenOCD for the reset: TI's for the CC2340R5 (folder in `TI_OCD`, default `~/ti/ti-openocd`) and xPack 0.12.0-7 for the MSPM0G3519 (folder in `OCD`, default `~/xpack-openocd-0.12.0-7`).

## Changes to upstream

None to any upstream file. Added: a FAL flash driver over TI's flash calls (`board/fal_port.c`, and `board/lp-mspm0g3519/fal_port.c` for the other board), configuration headers (`fal_cfg.h`, `fdb_cfg.h`, `cmb_user_cfg.h`, `shell_user_cfg.h`), `board/startup.c` (TI's start-up file with a hard-fault vector that calls CmBacktrace, then resets), `board/lpf3_armink.cmd` (TI's linker script plus the symbols CmBacktrace and letter-shell need), `board/hal.c` (clock, UART transmit enable, microsecond counter) and `app/main.c` (the test commands).

## LP-EM-CC2340R5: build and run

Checked 2026-12-05 on macOS with SimpleLink Low Power F3 SDK 9.21.00.36 (driverlib only, no RTOS), TI Arm Clang 5.1.1.LTS and UniFlash 9.6.0. Cortex-M0+ at 48 MHz, 512 kB flash, 36 kB RAM. FlashDB takes 17.7 kB of flash, CmBacktrace 2.9 kB and letter-shell 7.1 kB. A Mac drove the board over the console.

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
FRL_PROBE=<probe serial> python3 -I host/flashdb_test.py --run 1 --rounds 8 --log logs/my-flashdb-run1.log
FRL_PROBE=<probe serial> python3 -I host/cmb_test.py --elf out/armink-g8-c512-s32/armink.out --run 1 --log logs/my-cmb-run1.log
```

The build arguments default to 8, 64 and 8 (the library's own cache sizes, not measured here); the tested image uses 512 and 32 so that a key lookup does not scan a whole 64 kB. Output is `out/armink-g8-c512-s32/armink.out` with `.hex`, `.map` and `size.txt`; the build takes about 90 s. The reset is an nRST pulse through the probe, and the chip starts the program about 8 s later. A FlashDB run takes about 25 minutes, most of it the 50 cut-and-reboot cycles.

Results: FlashDB on the CC2340R5 and the one lost key; CmBacktrace.

## LP-MSPM0G3519: build and run

Checked 2026-12-05 on one LP-MSPM0G3519 (Cortex-M0+, 80 MHz, 512 kB flash in two banks, 128 kB RAM) with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, xPack OpenOCD 0.12.0-7 and DriverLib flash calls only (no RTOS). The flash keeps an ECC for every 64-bit word, so FlashDB runs at 64-bit write granularity here: each status step takes a word of its own, and no word is programmed twice between erases.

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
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/flashdb_test.py --run 1 --rounds 4 --log logs/my-g3519-flashdb-run1.log
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/cmb_test.py --elf out/g3519-g64-c512-s32/armink.out --run 1 --log logs/my-g3519-cmb-run1.log
ARMINK_BOARD=g3519 FRL_PROBE=<probe serial> python3 -I host/g3519_hunt.py --elf out/g3519-g64-c512-s32/armink.out --cuts 180 --resume --log logs/my-g3519-cut-hunt-part3.txt
```

Results: FlashDB on the MSPM0G3519 (10 of 10 in each of 3 runs), the cut hunt (1,030 cuts, 2 lost keys), CmBacktrace.


## If it does not work

### The console prints nothing
**Setup or handling.** The driver must enable UART transmit first; `board/hal.c` does.

### `reset run` or `reset halt` through the probe does not restart the program
**Tool or docs.** Seen on the CC2340R5 through the probe; the cause was not traced. An nRST pulse with polling off restarts it, and the host script uses that.

### FlashDB key lookups scan the whole partition and are slow
**Setup or handling.** FlashDB's default caches (64 key entries, 8 sector entries) leave a lookup scanning the partition. Build with `bash build.sh 8 512 32`.

### FlashDB key missing after a reset (`ctr` not found, or `stale=1`)
**Third-party behavior** on the MSPM0G3519, suspected on the CC2340R5. Seen twice on the MSPM0G3519 at 64-bit granularity and once on the CC2340R5 at 8-bit granularity. On the MSPM0G3519 both kept dumps lose the key when the unmodified library opens them on a Mac. A host simulation loses keys with the caches on and none with both caches set to 0, at 8 and 64 bits (see FlashDB). Building with `FDB_KV_CACHE_TABLE_SIZE` and `FDB_SECTOR_CACHE_TABLE_SIZE` at 0 is the setting that lost nothing in the simulation; lookups then scan the partition. That build was not run on a board.

### The host loses console characters after a reset on the MSPM0G3519
**Setup or handling.** Board output is not lost. With the serial port held open across TI's `xds110reset`, a numbered line every 10 ms for 5 s arrived whole in 60 of 60 resets (start delays of 0, 50 and 500 ms in the firmware, 20 resets each, `consoletest/logs/hold-d*.txt`). A host that opens the port after the reset misses what was printed before the open: 20 or 21 of the 500 lines, the port opening about 200 ms after the reset, in 20 of 20 resets, with one garbled line in one run (`consoletest/logs/reopen-d0.txt`). Hold the port open across the reset. The loss of the first command's characters after a reset (see the entry below) was not tested the same way, so where it happens is not known.

### letter-shell prints `Command not Found` after a reset
**Unknown.** The first characters after a reset can be lost while the shell prints its banner. Send an empty line until the prompt returns and repeat the command, as `host/` does.

### The host scripts exit asking for `FRL_PROBE`
**Setup or handling.** Set `FRL_PROBE` to your probe's serial number, and `TI_OCD` or `OCD` if the OpenOCD folder is not at the default.

### Which FlashDB write granularity do I set?
8 bits was run on the CC2340R5 and 64 bits on the MSPM0G3519 (its flash has an ECC per 64-bit word). 32 and 64 bits were not tried on the CC2340R5.

