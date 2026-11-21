# littlefs, a power-loss-safe file system, on the LP-MSPM0G3519 with its files unchanged

Yes. [littlefs](https://github.com/littlefs-project/littlefs) v2.11.3 (BSD-3-Clause) runs on the LP-MSPM0G3519's own flash with no edit to any littlefs file: 18.5 kB of flash for the file system, 912 B of RAM, and a 67-line block device on DriverLib's flash controller calls. A Mac reset the board 200 times at random moments while it was writing, 100 of them mid-write and 100 inside the boot's own writes, and all 200 boots mounted without formatting with every file whole and the counters consistent. The reset is a pulse on the board's nRST pin, not a supply drop (see the limits).

Terms: [vocab](../../docs/vocab.md) and the [LP-MSPM0G3519 FAQ](../../mspm0g3519/FAQ.md). A **block device** is the small set of read, program and erase functions a file system calls to reach its storage. **nRST** is the chip's reset pin, which the debug probe can pulse. 1 kB = 1,024 bytes. Checked 2026-11-14 on macOS 26.5.1 (Apple silicon) with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, UniFlash 9.6.0 (DSLite) and xPack OpenOCD 0.12.0.

## Where the file system lives

| Item | Value |
|---|---|
| Region | 0x00070000 to 0x0007FFFF, the top 64 kB of the 512 kB main flash (bank 1 is 0x00040000 to 0x0007FFFF) |
| Program image | starts at 0x00000000 in bank 0; the demo image is 21.9 kB, so the two never share a sector |
| Geometry | 64 blocks of 1 kB (one flash sector each), program unit 8 B (one flash word with its hardware ECC), read unit 16 B |
| RAM buffers | read cache, program cache and file cache 256 B each, lookahead 16 B, all static (`LFS_NO_MALLOC`) |
| Calls | `DL_FlashCTL_eraseMemoryFromRAM` and `DL_FlashCTL_programMemoryBlockingFromRAM64WithECCGenerated`, with a sector unprotect before each; reads are plain memory copies |

## Build

```bash
bash build.sh            # the demo image: out/demo/littlefs-demo.out
bash build.sh powerloss  # the test image: boot steps, then a write loop for the reset test
bash build.sh format     # the test image plus a format on every boot; run it once for a clean start
```

Each takes a few seconds. The littlefs source comes from `third-party/littlefs` (tag `v2.11.3`, commit `6cb4e86`, unmodified); `SDK` and `TC` default to TI's install folders on macOS. The options set on the compiler line are `LFS_NO_MALLOC`, `LFS_NO_ASSERT`, `LFS_NO_DEBUG`, `LFS_NO_WARN` and `LFS_NO_ERROR`. No SysConfig is used: `app/hal.c` sets the 80 MHz clock and UART0 from DriverLib directly.

## Run the demo

Back up the board first (two DSLite reads of main flash, data flash and NONMAIN, compared). Then:

```bash
/Applications/ti/uniflash_9.6.0/dslite.sh --mode flash -c ../../mspm0g3519/MSPM0G3519_<your-probe-serial>.ccxml -e -f -v out/demo/littlefs-demo.out
FRL_PROBE=<your-probe-serial> python3 -I host/console.py 6      # holds the probe's serial port open; reset the board while it runs
```

Console: UART0 on PA10 and PA11 through the probe, 115200. One boot prints:

```text
LFS v2.11.3 MSPM0G3519 flash 0x70000 64x1kB
CHK formatted=0 boot=2 ctr=-1 blob=-2 log=2 gaps=0 last=2 mount_us=2028
READY boot=3
LS d 0 .
LS d 0 ..
LS - 21 boot.log
LS - 4 boot
FS blocks_used=2 of 64 disk_version=0x00020001
BENCH run=1 write_us=49905 flash_us=38584 erases=5 progs=19 read_us=6014 ok=1
...
DEMO DONE
```

`CHK` is what the boot found before it changed anything; `READY boot=3` is the boot counter after this boot's write; `LS` lists the root directory; the green LED then blinks. The demo mounts (and formats if the mount fails), bumps the boot counter file, appends `boot 3` to `boot.log`, and times mount, a 4 kB write and a 4 kB read.

## Run the power-loss test

```bash
bash build.sh format       # flash it, reset the board once, see READY boot=1
bash build.sh powerloss    # flash it
python3 -I host/powerloss.py --a 100 --b 100 --log logs/powerloss.log
```

The image rewrites a 4 kB file (a sequence number, a pattern from it and a CRC) and then a counter file in a loop. The script holds the serial port, starts OpenOCD over the probe and pulses nRST (`adapter assert srst`, then `adapter deassert srst`) at random moments. It reads the `CHK` line the next boot prints and judges it.

- Phase A, mid-write: reset a random 0 to 500 ms after the loop started.
- Phase B, during boot: reset, then reset again a random 3 to 60 ms later. A boot takes about 35 to 75 ms from reset to `READY` (four boots timed), so the second reset lands in the mount, the checks, the boot counter write or the log append.
- A boot is clean when littlefs mounted without a format, the counter, the 4 kB file (CRC and pattern) and `boot.log` all read back whole, the 4 kB file's number equals the counter or is one more, and the boot counter is what the previous boot printed (phase B allows one more, when the cut-off boot had already written it).

`host/coverage.py` checks how hard this pushes: it halts the running loop 300 times at random moments and reads which flash call it is in.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Flash, littlefs alone | 18.5 kB | `lfs.c` 18.4 kB plus `lfs_util.c` 116 B, `-Os`, options above | measured | `data/results/mspm0g3519.csv` |
| Flash, whole demo image | 21.9 kB | littlefs, block device, console, clock, startup | measured | `ports/littlefs/logs/build-demo.txt` |
| RAM, littlefs | 912 B | 128 B state, three 256 B caches, 16 B lookahead; stack and the demo's 8 kB log buffer not counted | measured | `ports/littlefs/logs/littlefs-demo.map` |
| Mount | median 1,848 us, 469 to 2,985 us | 12 mounts, 3 in each of 4 boots, 80 MHz | measured | `ports/littlefs/logs/demo-runs.txt` |
| Write a 4 kB file | median 55.0 ms, 47.6 to 81.3 ms (about 72 kB/s) | 12 writes, create or truncate then close; 5 erases and about 18 program calls each; 38 to 55 ms of it inside those calls | measured | `ports/littlefs/logs/demo-runs.txt` |
| Read a 4 kB file | median 5.86 ms, 5.04 to 6.42 ms (about 683 kB/s) | 12 reads in 128 B steps with CRC-32 and a byte compare | measured | `ports/littlefs/logs/demo-runs.txt` |
| Reset mid-write | 100 of 100 boots clean | random 0 to 500 ms; 79 percent of random moments are inside a block erase or program call (238 of 300 halts: 197 program, 41 erase) | measured | `ports/littlefs/logs/powerloss.log`, `coverage.log` |
| Reset during boot | 100 of 100 boots clean | double reset 3 to 60 ms apart; in 76 of the 100 the cut-off boot had already advanced the boot counter, in 28 its log line was missing | measured | `ports/littlefs/logs/powerloss.log` |
| Hangs, formats, NMIs | 0 | across the 200 resets | measured | `ports/littlefs/logs/powerloss.log` |

Timing method: SysTick (1 ms reload) plus its down-counter, so each figure carries about 1 us of timer error. Mount time follows how full the root directory's log block is, which is why it moves between boots. Write times vary between boots because erase and program time vary.

## Limits

- The reset is a pulse on nRST, not a falling supply. A real brown-out can stop a flash command at a point a reset does not, and nothing here tests that. What the test shows is that cutting littlefs off at random points in its own operations leaves a mountable file system with the data this code checks.
- The write loop runs at one speed, about 15 file rewrites a second, and 200 resets is a sample, not a proof: 0 failures in 200 puts the true failure rate under about 1.5 percent at 95 percent confidence.
- Only the top 64 kB of flash is used, and wear leveling was not pushed toward its limit.
- Stack depth of littlefs was not measured; the build reserves 2 kB.
- Reading a flash word that a cut-off program left with a bad ECC code could raise the chip's NMI. The firmware prints `NMI idx=` and waits if that happens. It did not happen in 200 resets, so the case is not shown to be handled, only not seen.
- littlefs's own files are not edited; the port is the block device in `app/lfs_flash.c`.

## If you see this

| What you see | Cause | Do this | Check |
|---|---|---|---|
| `host/powerloss.py` prints `OpenOCD telnet port did not open` | `telnet_port` was set after `init`, or another OpenOCD owns the probe | Set it before `init` (the script does); `pkill -f openocd` | The script starts |
| A DSLite memory read prints its usage text and writes no file | The mode comes first: `dslite.sh --mode memory -c <ccxml> -r 0x0,0x20000 -o file` (the length is in 32-bit words) | Use that form | The file is 512 kB |
| The console shows lines of an older boot before the new one | A reset cut the previous boot short and its text was still in the pipe | `host/powerloss.py` keeps only the text after the last banner | One `CHK` and one `READY` per judged boot |
| Mid-write boots are flagged because `boot.log` has a skipped number that nothing lost | A boot cut off after its counter write leaves a skipped number, and it shows one boot later | The check expects one new skipped number after such a boot (fixed in the script, see the run page) | Phase A passes 100 of 100 |
| `import serial` fails | pyserial is not installed on a stock Mac | `host/console.py` uses only the standard library (`termios`) | It prints the boot lines |

## Where these facts come from

Run on one LP-MSPM0G3519 on 2026-11-14, backed up first with two identical DSLite reads of main flash (512 kB), data flash and NONMAIN. Files: `app/` (our code), `build.sh`, `host/` (console, power-loss and coverage scripts), `logs/` (build logs, the linker map, the demo runs, the power-loss log with its random seed, the coverage log, the format run), `PORT-ENTRY.json`. littlefs source and hashes: `third-party/littlefs/SOURCE.md`. Run page: `docs/experiments/2026-11-14-littlefs-g3519.md`. Rows: `data/results/mspm0g3519.csv`. Board notes: `mspm0g3519/AGENTS.md`, `mspm0g3519/FAQ.md`.
