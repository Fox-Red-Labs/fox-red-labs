# Crash-dump kit for MSPM0: name the function and line of a HardFault after the reset

After a HardFault, the chip resets and your Mac names the function and line that crashed from the build's ELF file. It refuses an ELF that is not the build that crashed. This ran 3 times each on the LP-MSPM0L2228, the LP-MSPM0L1306 and the LP-MSPM0C1104 (a part with 1 kB of RAM). On the Cortex-M33 boards LP-MSPM33C321A and LP-AM13E230 it also gives the reason and names stack overflows: CORTEX-M33.md. The kit is 1.47 kB of flash (1.39 kB in the small build) and 584 bytes of RAM (392 in the small build).

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md), [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md), [LP-MSPM0C1104 FAQ](../../mspm0c1104/FAQ.md). 1 kB = 1,024 bytes. A **HardFault** is the Cortex-M exception for a bad access or instruction. **`.noinit`** is a RAM section the start-up code does not clear. An **ELF** file is the build's program file, with the function names and line numbers.

Status: works on five boards; the tables on this page are the three Cortex-M0+ ones. Checked 2026-12-14 on a Mac with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07 and SysConfig 1.28.0 (`logs/tool-versions.txt`). License: BSD-3-Clause. This page cites only the final runs; earlier runs stay in `logs/` as history.

## What you get

| Per board, 3 runs each | LP-MSPM0L2228 | LP-MSPM0L1306 | LP-MSPM0C1104, default | LP-MSPM0C1104, small |
|---|---|---|---|---|
| Records kept with a good CRC | 15 of 15 (5 fault kinds) | 18 of 18 (6 kinds) | 18 of 18 | 18 of 18 |
| Null call, unaligned load, undefined instruction named to function and line | 9 of 9 | 9 of 9 | 9 of 9 | 9 of 9 |
| Stack overflow recorded, not named | 3 of 3 | 3 of 3 | 3 of 3 | 3 of 3 |
| Right ELF decoded | 15 of 15 | 18 of 18 | 18 of 18 | 18 of 18 |
| Wrong ELF refused (exit 3, no names) | 15 of 15 | 18 of 18 | 18 of 18 | 18 of 18 |
| Kit flash (object text) | 1.47 kB | 1.47 kB | 1.47 kB | 1.39 kB |
| Kit RAM block (plus a 4 B flag) | 584 B | 584 B | 584 B | 392 B |
| Whole example image, flash | 3.18 kB | 3.59 kB | 3.58 kB | 3.51 kB |
| Cycles, handler entry to reset request, faults 1 to 3 (overflow; soft fault) | 8,892 (8,435; 8,897) | 8,911 (8,507; 8,914; NMI 8,911) | not available | not available |
| Crash stack used | not printed | 124 of 256 B | 124 of 256 B | 116 of 160 B |

The soft fault (`crashdump_soft_fault()`) was recorded and named 3 of 3 on every board; the NMI pended from software, 3 of 3 on the L1306 and C1104. Sources: `SUMMARY.md` in each `logs/final-mspm0*/` folder; every number is a row in `RESULTS-ROWS.csv`. `CYC` includes the CRC; the record's own handler-cycles field stops before it.

## Limits

- **Stack overflow is recorded but not named** (tested on board, 3 of 3 on all three boards). The stack pointer ends outside RAM and the record has no pc or lr. Suspected cause: no valid address to push a frame to; the core did not lock up, and why was not checked.
- **That fault takes up to 60 s on the L1306 and C1104** (tested on board). Their RAM starts at 0x20000000, yet the recorded stack pointer is just below address 0 (SMALL-PARTS.md); why it takes so long was not traced. The 60 s is the runner's wait (90 s on the L2228); no log records the time taken. Do not reset the board by hand before the record prints.
- **A second fault keeps the first record** (host-tested); later faults are only counted in `DROP` (faults that came while a record was held; the L1306 and C1104 examples print it, 0 in every run).
- **A fault on a process stack** (an RTOS task) that lies below the main stack's floor is also flagged `SP_BELOW`, as if it had overflowed (read in code; not run on a board).
- **An NMI that arrives during a HardFault capture can corrupt the record** (read in code, not run).
- **A fault before `crashdump_init`** is flagged `NO_BOUNDS` and reads no frame (host test only, 4 of 4; not run on a board).
- **Not run:** the flash-store switch (`board/flash_hook.c`, built with an earlier kit) and the 4-word build (376 B block, built only).
- **No real application ran beside the kit on the 1 kB part.** The 304 B (default) and 496 B (small) left over are arithmetic: 1,024 minus 136 minus the block.
- **The build id changes with the build folder**, because the objects carry the path. Keep the ELF of every build.
- **The wrong-ELF tests** used the L1306 build's ELF (L2228), a rebuild at another optimization level (L1306) or the other build (C1104). A close rebuild of the same source was not tried.
- **No cycle count on the C1104**: SysTick does nothing on that chip, so the number reads 0 and no time is claimed. Fault-to-reset times are in cycles because no log records the clock.
- The L2228 example has no NMI command; the NMI path ran only on the other two boards. ARMv6-M has no fault status registers, so the record cannot say why a fault happened.

## What a record looks like

After a reset, the example prints a `CD1:` line (`logs/final-mspm0l2228/console-run1-fault2.txt`). Decode it against the ELF that was flashed:

```bash
python3 ports/crashdump-mspm0/host/crashdump_decode.py --elf <your .out or .elf> --file console.log
```

Right ELF, exit 0 (excerpt of `logs/final-mspm0l2228/decode-right-run1-fault2.txt`):

```
crashdump record (format version 2): HardFault, build id 0x43741871 (matches the ELF), CRC OK
boot reset cause before the fault: 0x1d   handler cycles (entry to before CRC): 387
flags: FRAME_OK, STACK_OK
pc -> fault_unaligned+0x4  main.c:42
lr -> main+0x2be  main.c:75
```

Wrong ELF, exit 3, no function names (`logs/final-mspm0l2228/decode-wrong-run1-fault2.txt`):

```
decode refused: wrong ELF: the record is from build id 0x43741871, this ELF is build id 0xc9c42309
```

A record or ELF with no build id is refused with exit 4 unless you pass `--allow-unverified`. See [BUILD-ID.md](BUILD-ID.md).

## Add the kit to your project

1. Copy `crashdump/crashdump.c`, `crashdump/crashdump.h` and `board/gen_build_id.py` into your project. Compile `crashdump.c` with your sources (Thumb, Cortex-M0+). Remove your own `HardFault_Handler` and `NMI_Handler`; the kit defines them (`-DCRASHDUMP_NMI=0` leaves NMI alone).
2. The kit puts its block in `.TI.noinit`; add the linker line below.
3. After the clock is up, read the reset cause once and call `crashdump_init(ram_start, ram_end, stack_floor, crashdump_build_id, reset_cause)`.
4. After the UART is up: `if (crashdump_pending()) { uint32_t n; const uint32_t *r = crashdump_read(&n); crashdump_to_hex(putc, r, n); crashdump_clear(); }`. `stack_floor` in step 3 is the lowest address the stack may reach (0 if unknown).
5. In the build script, after compiling every object and before the link, make the id and link it in (`build.sh` does this):

```bash
python3 gen_build_id.py build_id.c linker.cmd o/*.o     # prints: build id 0x........
tiarmclang -Os <your flags> -c build_id.c -o o/build_id.o
```

Back the board up first (`python3 tools/frl/frl.py backup --board mspm0l2228 --probe <probe serial>`). Flashing replaces the program on the board; `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>` puts the backup back (`logs/final-mspm0l2228/restore.txt`). Run every command from the repository root. The kit writes no NONMAIN (the chip's boot-settings region).

**Linker (TI Arm Clang).** `type = NOINIT` stops the start-up code clearing the section; without it the record is erased on every boot. Put it before `.bss`:

```
.TI.noinit : type = NOINIT > SRAM
.bss       : > SRAM
```

Carve a window from the top of RAM for it so a stack overflow cannot overwrite it (`build.sh` does this). With GNU Arm the section is `.noinit`; check the map for a zero-init entry.

**Settings** (compiler `-D`): `CRASHDUMP_STACK_WORDS` (32), `CRASHDUMP_CRASH_STACK_BYTES` (256), `CRASHDUMP_NMI` (1), `CRASHDUMP_ENABLE_FLASH` (0), `CRASHDUMP_CYCLES_FN()`.

## Try the example

```bash
ports/crashdump-mspm0/build.sh                      # L2228
python3 ports/crashdump-mspm0/host/test_crashdump.py   # 32 tests, about 1 s
ports/crashdump-mspm0/board/build_small.sh mspm0l1306 default     # L1306
ports/crashdump-mspm0/board/build_small.sh mspm0c1104 default     # C1104
WORDS=8 CSTACK=160 ports/crashdump-mspm0/board/build_small.sh mspm0c1104 small
```

Flash the L2228 with `python3 tools/frl/frl.py flash --board mspm0l2228 --probe <probe serial> --image out-crashdump/crashdump/crashdump.out`; it ends with `OK: programmed and read back crashdump.out` (`logs/final-mspm0l2228/flash.txt`). Open the board's USB serial port in a terminal program (on a Mac `/dev/cu.usbmodem<probe serial>1`, 115200 baud; TX/RX pins PA10/PA11 on the L2228, PA8/PA9 on the L1306, PA27/PA26 on the C1104) and type `1` (null call), `2` (unaligned load), `3` (undefined instruction), `4` (stack overflow) or `5` (soft fault). The board resets and prints `BOOT`, the `CD1:` line, `CYC` and `READY`.

## Cortex-M33

The same kit runs on the Cortex-M33, where it also prints the reason and names a stack overflow: 36 of 36 faults named on the LP-MSPM33C321A and on the LP-AM13E230. Results and steps: CORTEX-M33.md.

## 1 kB parts

The default block is 584 B, 57 percent of the C1104's RAM. The small build (8 stack words, 160 B crash stack) is 392 B and ran the same fault set with the same results; the capture used 116 B of the 160 B (margin 44 B; keep about 40 B). The return-address list is shorter; pc, lr and the name are the same. Detail: SMALL-PARTS.md.

## If you see this

- **`BOOT ... pending=0` after a fault.** The record did not survive: check the map for a zero-init entry on `.noinit`.
- **After `FAULT 4` the decoder shows no pc.** Expected; see the limits. If the board prints nothing at all, wait the full 60 s, then use the board's recovery table (`mspm0l2228/FAQ.md`): `tools/recovery/mspm0_recover.sh` is the method recorded as proven there.
- **`decode error: bad magic` or `CRC BAD`.** A character was lost or the line was cut. The record prints once and is then cleared, so log the console to a file before you fault the board.
- **`decode refused: wrong ELF`.** Use the ELF of the build that is on the board.

Next: copy `crashdump/` into your project with the five steps above, then fault it once with `crashdump_soft_fault()`.

## Files and sources

Kit: `crashdump/`. Decoder and tests: `host/`. Examples and build scripts: `board/`, `build.sh`. Backup and restore: `backup.txt` and `restore.txt` in each `logs/final-*/` folder (main flash and NONMAIN read back equal).
