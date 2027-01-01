# Zephyr MSPM0 flash driver on LP-MSPM0G3507, LP-MSPM0L2228, LP-MSPM0L1306 and LP-MSPM33C321A (pull requests 91500 and 127578)

**STATUS: ran 2026-12-13 to 2026-12-14. Four boards, 3 resets each, restored and read back equal. One behaviour to know: the driver does not check that a word is erased before a write, confirmed a second way. The G3507 and L2228 results are [posted on pull request 91500](https://github.com/zephyrproject-rtos/zephyr/pull/91500#issuecomment-7880247555) (2026-12-19); the L1306 and MSPM33 results are not. On 2026-12-31 the LP-MSPM0G3519 ran one more test, 8-byte writes to addresses ending in 8: stored correctly, 3 of 3; a reply is drafted, not posted.**

**What you get.** The flash driver of open Zephyr pull request 91500 (head `db62e0920`) erases, writes and reads correctly on three MSPM0 boards, and the MSPM33 flash controller commits of pull request 127578 do the same on the LP-MSPM33C321A. One thing to know: a write of a different pattern onto an already programmed word returns 0 and leaves the word at all zero bits, on all four boards. The two test patterns have no 1 bits in common, so all zero is also what NOR flash gives when it can only clear bits; this run does not show a driver fault. Erase the sector first.

| Board | Sample | Passed (3 resets) | Note |
|---|---|---|---|
| G3507, L2228, M33 | ztest, nvs, settings | 3 of 3 each | ztest 6 pass, 3 skip (packet limit, get_size, supply gpios); settings needs `overlays/storage-nvs.conf` |
| G3507, L2228, M33, L1306 | boundary app (`app/`) | 21 of 23 each run | the 2: unerased-word write |
| L1306 | ztest | not run | does not link: RAM overflows by 5.8 kB (4 kB of RAM) |
| L1306 | nvs | 3 of 3 | needs `overlays/l1306-nvs.conf` (logging off, stacks cut); stock overflows by 1.0 kB |
| L1306 | settings | 3 of 3 | needs a 1,024-byte main stack (below) |

Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. **NVS** is Zephyr's flash key-value store; **settings** is its settings store, here on NVS; **ztest** is its test framework; **NONMAIN** is the flash area with the chip's boot settings; **MCUboot** is Zephyr's bootloader; **ECC** is the error-correcting bits stored with each flash word; **XDS110** is the debug probe on the LaunchPad; **`frl`** is `tools/frl`, this repository's flash tool. Run on a Mac, Zephyr SDK 1.0.1 with GCC 14.3.0 (`logs/tool-versions.txt`), console 115200.

Image sizes are in `logs/<board>/build-sizes.txt`: the linker's report for the G3507, L2228 and L1306 builds, and flash bytes from the kept ELF files for the M33. The G3507 nvs image is 27.9 kB of flash.

## What was tested

G3507 (128 kB flash, 8 B words) and L2228 (256 kB) run 91500 at `db62e0920`, storage partitions 0x1c000 (16 kB) and 0x38000 (32 kB). The L1306 (64 kB flash, 4 kB RAM) runs the same tree plus `overlays/l1306-storage.overlay` (0xe000, 8 kB) and the out-of-tree board from `mspm0l1306/zephyr`. The M33 (1 MB, 16 B words, partition 0xf0000, 64 kB) runs main `1f784729c` + 91500's six commits + four MSPM33 commits of 127578 + `m33-rename-fix.patch` (`trees.sh`). The pull request's board files pick the MCUboot slot at 0x8000 as the code partition; these runs drop that choice with `overlays/nocode.overlay` for the G3507 and L2228.

## Boundary pass (`app/src/main.c`, storage partition only)

Same on all four boards: erase and write at the first sector and at the last word read back equal; a 64-byte write across a sector boundary reads back equal; unaligned write offset, unaligned write length, unaligned erase, a write past the end of the partition, a read past the end and a read past the end of flash all return -22 (EINVAL).

**Write to an unerased cell.** Writing a different pattern onto a word that already holds data returns 0, and the word reads all zero bits (`a0a1...` then `5f5e...` gives `0000...`; the AND of the two is also zero, so this run cannot say whether the controller ANDs or forces zeros). Writing the same data again also returns 0 (`logs/g3507/boundary.txt`). The driver (`drivers/flash/flash_soc_ti_mspm0.c`) was read before the run as having no erased-cell check (`EXPECTATION.txt`), and the run fits that. Confirmed a second way: OpenOCD read `0x1c000: 00000000 00000000` on the G3507 (`logs/g3507/second-way-openocd-read.txt`). Whether the ECC bits stay valid after such a write was not tested.

**Time.** A sector erase of a programmed sector takes 2.08 ms (L1306), 2.12 ms (G3507, L2228) and 2.59 ms (M33); a blank sector 51 to 136 microseconds; a word write 83 to 156 microseconds. The uptime clock over 20 write-and-erase pairs gives 2.19 to 2.67 ms per pair, which matches.

**L1306 settings fault, found and fixed (2026-12-19).** With a 768-byte main stack the sample prints `***** HARD FAULT *****` after `THE END`, in 4 of 4 runs on 2026-12-14 and 4 of 4 on 2026-12-19. The cause was this port's own setting, not the driver: `main` uses 912 to 952 bytes of stack and `overlays/l1306-settings.conf` gave it 768, so it wrote over the idle thread's stack below it, and the idle thread crashed when `main` returned. With Zephyr's default of 1,024 bytes it ran 10 times with no fault; a larger idle stack alone did not help (3 faults in 3 runs). The overlay now sets 1,024; the image uses 2,812 B of the 4 kB of RAM (`logs/l1306/stack-2026-12-19/`).

## 8-byte writes on a part with a 16-byte flash word (LP-MSPM0G3519, 2026-12-31)

An automated review comment on pull request 91500 says a one-word write to an address ending in 8 may go wrong on parts with a 128-bit flash bus, because the driver always loads CMDDATA0 and CMDDATA1. TI's header gives the G351x a 128-bit flash word (`FLASHCTL_SYS_DATAWIDTH` 128 in `mspm0g351x.h`; 64 in `mspm0g350x.h`), and the pull request gives the G3519 `write-block-size = <8>`. `app-word8/` asks only this, in the first two sectors of the storage partition (0x78000).

| Write | Read back (3 of 3 resets) |
|---|---|
| 8 bytes at 0x78008 only | the data; 0x78000 and 0x78010 to 0x7801f still 0xff |
| then 8 bytes at 0x78000 | both halves hold their own data |
| 8 bytes at 0x78010, then 0x78018 | both halves hold their own data |
| 64 bytes in one call at 0x78048 | equal; 0x78040 still 0xff |
| one sector, 128 single-word writes, the addresses ending in 8 first | all 128 8-byte pieces read back equal |

17 of 17 checks pass in each capture (`logs/g3519/word8.txt`); an OpenOCD read over SWD shows the same bytes (`logs/g3519/second-way-openocd-read.txt`). This met `logs/g3519/EXPECTATION.txt`, written first. TI's `DL_FlashCTL_programMemory64` loads the same two registers for any address. In the captures of resets 2 and 3 the board restarts once part-way and then runs to the end; the reset script's OpenOCD connect is the likely cause, not checked. Not tested: the other parts whose header says 128 (MSPM0G151x, L111x, H321x) and a 16-byte write block.

Build: copy `app-word8` to `<workspace>/word8-app`, then `build.sh z91500 lp_mspm0g3519 ../word8-app <out> -DEXTRA_DTC_OVERLAY_FILE=<full path>/overlays/nocode.overlay` (17,276 B of flash). Run it with `run.sh` as in Reproduce.

**The restore did not go the usual way.** After this image ran, `frl restore` failed (`Unknown Device ID[0x0]`, then FRL-E005, DEVICEID 0x00000000). `tools/recovery/mspm0_reconnect.sh mspm0g3519 <probe serial> <backup folder>` wrote the backup and read it back equal; it took 738 s for 512 kB. A fresh backup then gave main flash sha256 `2d9d9140` and NONMAIN `faaa1409`, both equal to before (`logs/g3519/restore.txt`, `recovery/ladder.txt`, `restore-proof.txt`). Why the ID reads 0 is not known; it is in the board's recovery table.

## Against `EXPECTATION.txt`

Met: partition, alignment and range errors, the 3 of 3 passes, the restores, the nvs size. Missed: the unerased-word write (expected -EIO, got 0); erase time (about 2x faster than the 4 to 10 ms guess, which was not from the data sheet).

## Findings about the pull requests

1. 91500: the unerased-word write above.
2. 127578's M33 commits use two names that the 91500 head spells differently: `FLASHCTL_WEPROTA_SECTORS` and `FLASHCTL_WEPROTB_GROUP` are `FLASHCTL_CMDWEPROTA_SECTORS` and `FLASHCTL_CMDWEPROTB_GROUP` there. `m33-rename-fix.patch` changes them; the M33 builds here use it. Its fifth commit (AM13 devicetree) conflicts with current main and was left out.
3. The runs add a storage partition on the L1306 with `overlays/l1306-storage.overlay` (`logs/l1306/boundary.txt` shows 0xe000, 8 kB), and the flash node works with the defaults.

## Reproduce

Flashing replaces the board's firmware and `frl restore` rewrites the whole main flash. Run `frl backup` first; to get back, run `frl restore` from that backup. Each board here came back with an equal main flash hash.

1. `python3 tools/frl/frl.py backup --board <board id> --probe <probe serial>` ends with the sizes and sha256 of main flash and NONMAIN, each `read twice, identical`.
2. `ports/zephyr-mspm0-flash-driver/trees.sh <zephyr clone> <workspace>` makes the trees. Then copy this folder's `app` to `<workspace>/ports-app`, where the boundary build looks for it.
3. `WS=<workspace> TC=<toolchain> VENV=<venv> OUTROOT=<out> ports/zephyr-mspm0-flash-driver/build-board.sh z91500 <zephyr board> <tag>` builds the four images (`z127578` for the M33, with `overlays/none.overlay` as a fourth argument) and prints each image's linker memory report. This script does not build the L1306's images: use `build.sh` for one sample at a time and pass `-DBOARD_ROOT=<repo>/mspm0l1306/zephyr`, `-DEXTRA_DTC_OVERLAY_FILE=<full path>/overlays/l1306-storage.overlay` and, for nvs, `-DEXTRA_CONF_FILE=<full path>/overlays/l1306-nvs.conf`. The ztest does not link there. The exact L1306 commands of these runs were not kept.
4. `ports/zephyr-mspm0-flash-driver/run.sh <board id> <probe serial> <image.elf> <log.txt> 12 3` flashes, resets 3 times and captures the console. The flash step prints `OK: programmed and read back`.
5. In the captures, look for `PROJECT EXECUTION SUCCESSFUL` (ztest), a `Reboot_counter` that rises (nvs), `*** THE END  ***` (settings) and `RESULT FAIL pass=21 fail=2` (boundary app).
6. `python3 tools/frl/frl.py restore <backup folder> --probe <probe serial>` prints `MATCH` for main flash and NONMAIN. Then take a fresh backup and compare the sha256 files (`restore-proofs/`).

## Safety and restore

No mass erase, factory reset, NONMAIN, BCR or BSL write, no other board. `frl restore` printed MATCH for main flash and NONMAIN on all four boards. Main flash sha256 starts `6f4cf7d6` (G3507), `daccc477` (L2228), `099e3e0d` (L1306), `38815588` (M33); NONMAIN `ae11f37c`, `598d39d7`, `8efad7ee`, `6c964d45`, equal before and after.

The image check before flashing called the G3507, L1306 and M33 images SAFE and refused all four L2228 images (`logs/l2228/preflight.txt`). That refusal is a false alarm: the check's recorded SRAM range is the SDK alias 0x20200000, and Zephyr links at 0x20000000, the same 32 kB. The four images were flashed anyway and ran.

## FAQ

### A write to flash returns 0 but the word reads all zero bits. Why?
The word was already programmed. The driver does not check that the cell is erased and the controller reports no failure. Erase the sector with `flash_erase` first, then write.

### Why do the build commands add `nocode.overlay`?
The pull request's board files choose the MCUboot slot at 0x8000 as the code partition; the runs here drop that choice. `build-board.sh` adds it; in your own build, pass `-DEXTRA_DTC_OVERLAY_FILE=<full path>/overlays/nocode.overlay`.

### The L1306 ztest does not link. Is that the driver?
No. The linker reports RAM overflowed by 5.8 kB against 4 kB of RAM (`logs/l1306/build-sizes.txt`).

### The M33 driver source uses `FLASHCTL_WEPROTA_SECTORS`, which the 91500 head does not define. What now?
Apply `m33-rename-fix.patch` after the cherry-picks; `trees.sh` does it.

### The L1306 nvs sample stops with ``region `RAM' overflowed by 1064 bytes``. Why?
It needs more than the chip's 4 kB of RAM. With logging off and the stacks cut (`overlays/l1306-nvs.conf`) it links and uses 2,112 B (`logs/l1306/build-sizes.txt`, build `nvs2`).

## Source and license

The folder holds no upstream source; `trees.sh` clones Zephyr and the TI HAL outside the repository. `m33-rename-fix.patch` is a 2-line change to Zephyr's `drivers/flash/flash_soc_ti_mspm0.c`, derived from that file. Zephyr is under the Apache License 2.0 (the `LICENSE` file at the root of the Zephyr repository). The other files here are our own. A product that ships Zephyr code distributes code under that license, and its maker reads the license terms.

## What this does not show

MCUboot swap; erase of the whole partition under power loss; ECC state after the unerased write; the other partitions (kept out of the test on purpose); the AM13 and G3519 boards; how much stack the nvs sample uses on the L1306 (it still has 768 bytes).

If your driver build shows the same all-zero result, erase the sector first before you write.
