# littlefs on the LP-MSPM33C321A survives a reset during a write, with its files whole

Works: [littlefs](https://github.com/littlefs-project/littlefs) v2.11.3 (BSD-3-Clause) runs on this chip's own flash with no littlefs file edited. A Mac pulsed the reset pin 100 times at random moments, 50 mid-write and 50 during boot: all 100 boots mounted without formatting, with every file whole. The reset is a pin pulse, not a supply drop.

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Boots clean after a reset | 100 of 100 | 1 s between boots, 1 run | measured | `logs/powerloss.log` |
| 4 kB write | 61.4 ms median (60.0 to 67.6) | 9 writes, each 3 erases and 18 or 19 program calls, CPU at 32 MHz | measured | `logs/demo-runs.txt` |
| 4 kB read with CRC | 8.6 ms median (7.2 to 10.0) | 9 reads | measured | `logs/demo-runs.txt` |
| Mount | 3.3 ms median (0.6 to 7.4) | 9 mounts; changed from boot to boot, cause not measured | measured | `logs/demo-runs.txt` |
| Flash, littlefs alone | 17.8 kB | `lfs.o` and `lfs_util.o`, `-Os` | measured | `logs/build-demo.txt` |
| Flash and RAM, demo image | 22.9 kB and 10.9 kB | an 8 kB log buffer and a 2 kB stack included | measured | `logs/build-demo.txt` |

Terms: [vocab](../../docs/vocab.md), [LP-MSPM33C321A FAQ](../../mspm33c321a/FAQ.md) (answer on [`poll off`](../../mspm33c321a/FAQ.md#why-does-the-chip-boot-twice-when-i-pulse-its-reset-pin-through-openocd)). **littlefs** is a small file system for microcontroller flash that is built to survive a reset in the middle of a write. A **block device** is the read, program and erase functions a file system calls to reach storage. **nRST** is the chip's reset pin. **NONMAIN** is the chip's boot-settings flash region. **Wear leveling** spreads erases over all blocks. 1 kB = 1,024 bytes.

## What is specific to this chip

`app/lfs_flash.c` is the [LP-MSPM0L2228 port's](../littlefs-mspm0l2228/README.md) block device with three changes:

- The region is the top 64 kB of the 1 MB main flash, 0x100F0000 to 0x100FFFFF, as 32 blocks of 2 kB (one sector each). The program unit stays 8 bytes.
- The flash controller takes the offset from 0x10000000, not the address.
- The code holds the flash semaphore (`DL_GSC_acquireFlashSemaphore`) during each erase and program.

## Build and run

Needs TI Arm Clang 5.1.1.LTS, MSPM33 SDK 1.04.00.00, SysConfig 1.28.0 and TI's OpenOCD fork (0.12.0+dev, built 2026-10-18). Flashing replaces the board's program and the demo formats the file system region, so back up first. From the repository root:

Get `<probe serial>` from `python3 tools/frl/frl.py detect`, which prints each probe's serial number ([setup guide](../../docs/frl.md)).

```bash
python3 tools/frl/frl.py backup --board mspm33c321a --probe <probe serial>
bash ports/littlefs-mspm33/build.sh
python3 tools/frl/frl.py flash --board mspm33c321a --image ports/littlefs-mspm33/out/demo/littlefs-demo.out --probe <probe serial>
export OCD="$(dirname "$(dirname "$(python3 tools/frl/toolpath.py ti_openocd)")")" OCD_TARGET=target/ti_mspm33.cfg OCD_AFTER_INIT="poll off"
python3 -I ports/littlefs-mspm0l2228/host/reset_read.py <probe serial> 6
```

The build ends with the size tables `== whole image` and `== littlefs only`. You should see `READY boot=N`, a directory listing, three `BENCH` lines ending `ok=1`, and `DEMO DONE`. `reset_read.py` prints the console for 6 seconds after the reset.

For the reset test, build and flash the `powerloss` image, then run the test (OpenOCD variables as above):

```bash
bash ports/littlefs-mspm33/build.sh powerloss
python3 tools/frl/frl.py flash --board mspm33c321a --image ports/littlefs-mspm33/out/powerloss/littlefs-powerloss.out --probe <probe serial>
python3 -I ports/littlefs-mspm0l2228/host/powerloss.py --a 50 --b 50 --gap 1.0 --seed 1219 --probe <probe serial> --log my-run.log
```

The last lines of `my-run.log` read `RESULT all: 100 of 100 clean, 0 hangs` (as in `logs/powerloss.log`). To undo: `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>`.

## If the boot counter runs ahead

Set OpenOCD's `poll off` after `init`. With polling on, 44 of 100 boots were flagged because the boot counter was ahead of the expected count, with every file still whole (`logs/powerloss-openocd-polling.log`). `ti_mspm33.cfg` resets the chip itself each time OpenOCD starts to examine it (its `examine-start` handler writes a system reset). Suspected: a pulse on nRST makes a polling OpenOCD examine the chip again, so one pulse gave two boots; the logs show only that `poll off` removes the extra boots. With `poll off` and the same random seed (1219), 0 of 100 were flagged (`logs/powerloss.log`).

## Limits

- A falling supply was not tested; it can stop a flash command at a point a reset does not.
- One board, one run of 100 resets. Wear leveling was not pushed toward its limit.
- CPU at 32 MHz only. One compiler version, `-Os`.
- In `logs/demo-runs.txt` the first boot's output is cut off partway in runs 2 and 3; run 1 shows two complete boots. The cause was not found ([FAQ](../../mspm33c321a/FAQ.md#why-is-the-first-boot-in-the-littlefs-demo-log-cut-off)).

## Where these facts come from

2026-12-19, one LP-MSPM33C321A on its XDS110 probe and a Mac (macOS version not recorded). `EXPECTATION.txt` was written before the first build, and its numbers held. The board was restored and read back equal (`logs/restore.txt`); NONMAIN was never written. Rows: `RESULTS-ROWS.csv`.

## Next step

Build the demo (`bash ports/littlefs-mspm33/build.sh`), flash it after the backup, and look for `DEMO DONE` and the `BENCH` lines. Then run the reset test with `poll off`. To run littlefs on a chip with 1 kB blocks, see the [LP-MSPM0L2228 port](../littlefs-mspm0l2228/README.md).
