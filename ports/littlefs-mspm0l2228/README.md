# littlefs on the LP-MSPM0L2228 survives a reset during a write, with its files unchanged

Yes, it runs, and 199 of 200 random resets left a boot the checker called clean. [littlefs](https://github.com/littlefs-project/littlefs) v2.11.3 (BSD-3-Clause) runs on the LP-MSPM0L2228's own flash with no edit to any littlefs file: 18.1 kB of flash for the file system and a 4 kB file written in a median of 68 ms. A Mac pulsed the board's reset pin 200 times at random moments, 100 mid-write and 100 inside the boot's own writes. Every boot mounted without formatting with every file whole, and the checker flagged one boot counter that ran one ahead of the last READY it had seen (see the limits). These were resets, not supply cuts (see the limits).

Terms: [vocab](../../docs/vocab.md) and the [LP-MSPM0L2228 FAQ](../../mspm0l2228/FAQ.md). A **block device** is the read, program and erase functions a file system calls to reach storage. **nRST** is the chip's reset pin. **Wear leveling** spreads erases over many sectors. 1 kB = 1,024 bytes. Checked 2026-12-14 on macOS with MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, UniFlash 9.6.0 (DSLite) and xPack OpenOCD 0.12.0 (`logs/tool-versions.txt`).

## What was measured

| Item | Value | Log |
|---|---|---|
| Flash, littlefs alone | 18.1 kB (`lfs.o` 18.0 kB plus `lfs_util.o` 116 B, `-Os`) | `logs/build-demo.txt` |
| Flash, whole demo image | 20.3 kB | `logs/build-demo.txt` |
| RAM, whole demo image | 9.2 kB, with an 8 kB read buffer for the log check and the 256 B stack; the block device holds 528 B | `logs/build-demo.txt` |
| Mount | median 5.3 ms, range 1.2 to 6.3 ms (9 mounts, 3 runs of 3) | `logs/demo-runs.txt` |
| 4 kB write | median 68.4 ms, range 66.0 to 82.4 ms (9 writes, each 5 erases and 18 or 19 program calls) | `logs/demo-runs.txt` |
| 4 kB read with CRC | median 14.5 ms, range 12.6 to 15.0 ms (9 reads) | `logs/demo-runs.txt` |
| Boots clean after a reset | 199 of 200: 99 of 100 mid-write, 100 of 100 during boot | `logs/powerloss.log` |
| Rerun with every byte traced, 1 s between boots | 200 of 200 mixed and 100 of 100 mid-write, all clean | `logs/powerloss-mixed.log`, `logs/powerloss-midwrite.log` |

Against the LP-MSPM0G3519 at 80 MHz (55 ms write, 5.9 ms read, [ports/littlefs](../littlefs/README.md)), the write is 1.2 times slower and the read 2.5 times slower at 32 MHz: erase and program time is set by the flash, the read check by the CPU (`EXPECTATION.txt` predicted 1.2 to 2 times for writes).

## Where the file system lives

The top 64 kB of the 256 kB main flash, 0x00030000 to 0x0003FFFF, as 64 blocks of 1 kB (one flash sector each), program unit 8 B (one flash word with its hardware ECC), read unit 16 B. The program image starts at 0x00000000, so the two never share a sector. SysConfig sets SYSOSC to 32 MHz and UART0 to 115200 on PA10 and PA11. The block device and test app come from [ports/littlefs](../littlefs/README.md) with a new base address, clock and UART setup. NONMAIN is never written.

## Run it

Flashing replaces the board's program image, and the `format` image erases the 64 kB file system region. Back up first, from the repo root:

```bash
python3 tools/frl/frl.py backup --board mspm0l2228 --probe <probe serial>
```

You should see `main flash ... read twice, identical` and a backup folder name. To undo everything, run `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`; it ends with `OK: restored and read back` and the board runs its shipped image again.

From `ports/littlefs-mspm0l2228`:

1. Build the demo image. The littlefs source comes from `third-party/littlefs` (tag `v2.11.3`, unmodified).
   ```bash
   bash build.sh
   ```
   You should see `out/demo/littlefs-demo.out` and a size listing.
2. Flash it.
   ```bash
   PROBE_SERIAL=<probe serial> bash ../../mspm0l2228/bench/dsflash.sh out/demo/littlefs-demo.out
   ```
   It exits 0 when the image is written.
3. Pulse nRST once and read the console for 6 seconds.
   ```bash
   python3 -I host/reset_read.py <probe serial> 6
   ```
   You should see `LFS v2.11.3 MSPM0L2228 flash 0x30000 64x1kB`, a `CHK` line, `READY boot=N`, a root directory listing, three `BENCH` lines and `DEMO DONE`.
4. For the reset test, run `bash build.sh format`, flash `out/format/littlefs-format.out` as in step 2 and run `reset_read.py` once (a clean start). Then run `bash build.sh powerloss`, flash `out/powerloss/littlefs-powerloss.out` and run:
   ```bash
   python3 -I host/powerloss.py --a 100 --b 100 --gap 1.0 --probe <probe serial> --log logs/my-run.log
   ```
   Each line ends `clean` or `NOT CLEAN`, and the last three lines give the phase results. 200 resets take about 5 minutes.

## Limits

- The first test of this port ended at 170 of 200 planned resets: the board's debug probe left USB after reset 170, with no pause between boots (`logs/powerloss-170.log`, all 170 clean). The cause was not found; fast resets are suspected, not shown. After a power-cycle of the probe's hub port, the full 200 ran (`logs/powerloss.log`). The pause between boots in that run is not recorded in its log. Resets in the boot-phase test come in pairs 3 to 60 ms apart.
- The one flagged boot is reset 12 of the 200-reset run (`logs/powerloss.log`, line 14): the counter read 16 where the last READY seen said 15. The file system was whole (counter 210, 4 kB file 210, log ends at 16 with no new gap). It is not explained, and it did not recur in 300 more resets with every byte time-stamped, 1 s apart (200 mixed and 100 mid-write, all clean). The image commits the counter before it prints READY, so a reset between the two leaves a number the host never sees; the traced rerun showed 11 such unseen numbers in 100 double-reset pairs, which the check accepts for that phase (`logs/trace-mixed.txt`, `host/trace_stats.py`).
- The checker also accepts a 4 kB file whose number is the counter or the counter plus one; 5 clean boots in `logs/powerloss.log` show the file one ahead of the counter (line 8 is one).
- The reset is a pulse on nRST through the probe, not a falling supply. A brown-out (a falling supply) can stop a flash command at a point a reset does not.
- Mount time changes with the length of `boot.log` and the flash state. Boot numbers rise by 2 per demo run because starting the reset script also resets the board once.
- Only the top 64 kB is used and wear leveling was not pushed toward its limit.

## What this does not show

Behavior when the supply falls, flash wear over time, or any result on another board. The vendor ships no littlefs example for this chip.

## FAQ

**The probe vanished from USB during a long reset loop.** Power-cycle the probe's hub port, then run the restore above.

**One boot showed a counter one ahead of the last READY.** Not explained; every file was whole (see the limits).

## Source and licence

littlefs v2.11.3 is BSD-3-Clause, with the copyright line "(c) 2022 The littlefs authors, (c) 2017 Arm Limited" in its `LICENSE.md`. Its source sits in `third-party/littlefs/` (hashes in `SOURCE.md`); this folder holds only our code (`app/`, `host/`, `build.sh`, `board/lfs.syscfg`), written for it.

Files: `app/`, `board/lfs.syscfg`, `build.sh`, `host/`, `logs/`, `EXPECTATION.txt`, `PORT-ENTRY.json`, `RESULTS-ROWS.csv`, `BOARD-DOC-LINES.md`.

Next: to test a real supply cut, run `python3 host/powerloss.py` on a board whose power you can switch, or read [ports/littlefs](../littlefs/README.md) for the same file system on the LP-MSPM0G3519.
