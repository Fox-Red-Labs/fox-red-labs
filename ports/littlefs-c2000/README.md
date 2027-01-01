# Does littlefs run on the LAUNCHXL-F2800137, with its 16-bit char?

Yes, with a patch, on a RAM block device. littlefs v2.11.3 (the pinned copy in `third-party/littlefs`) runs on the LAUNCHXL-F2800137 after a patch to two files (`patches/c28x.patch`). One image formats a 30-block file system in RAM and runs a self-check suite (files, directories, rename, append, truncate, fill to full, simulated power cuts) that passed in each of 3 resets. The image's final file system is dumped over the serial port and an unmodified host build of the same littlefs on a Mac reads the same files back, so the on-disk format is standard littlefs. The stock source does not build, because cl2000 has no `uint8_t`; with only that typedef added it builds and fails on the first call. The chip's flash was not used as storage, and nothing was tried across a real power loss.

Contents: Board, Storage model, Ten-minute path, One-command build, What was measured, What the fix costs, Limits, If you see this, Where these facts come from, Next step. Terms: [vocab](../../docs/vocab.md), [LAUNCHXL-F2800137 FAQ](../../c2000-launchpad/FAQ.md), this folder's [FAQ](FAQ.md). **littlefs** is a small power-loss-safe file system for microcontrollers. **Block device** is the storage layer under it (read, program, erase, sync). **Octet** is an 8-bit value; on this chip a C `char` is 16 bits, so an octet sits in one 16-bit word. **Probe** is the XDS110 debugger built into the board, **cJTAG** its 2-wire debug link and **SCI-A** the chip's first serial port (UART). **Cache**, **lookahead** and `block_cycles` are littlefs buffer and wear settings (`lfs.h`). **Superblock** is the file system's root record; **tag**, **ctz pair**, **move state** and **fcrc** are other littlefs record names from `lfs.c`. **Preflight** is `tools/preflight_image.py`, which checks a built image against the chip's memory map before a write. **CCStudio** is TI's IDE; only its command-line scripting runner (`ccs/scripting/run.sh`) is used, to write the flash and reset the chip. 1 kB = 1,024 bytes; sizes in bytes count 2 per C28x word. Checked 2026-12-13 with C2000 compiler cl2000 25.11.1.LTS, C2000Ware 26.02.00.00, CCStudio 21.0.1, pyserial 3.5, on macOS 26.5.1 with Apple clang 17.0.0 for the Mac mount; littlefs is tag v2.11.3 (`../../third-party/littlefs/SOURCE.md`); versions come from commands in `logs/versions.txt`.

## The board

| Part | Fact |
|---|---|
| Chip | TMS320F2800137, C28x CPU at 120 MHz: the value that `board/hw.c`'s `Device_init` call configures from the C2000Ware settings quoted in `logs/clock.txt`, not a measured frequency. It rests on the 20 MHz crystal value, which is the constant in `device.h` and is not otherwise shown in this folder. The firmware prints an `IDLE` line after every 2 s of timer time at 120 MHz; the last two `IDLE` lines of each run log (5 and 7) are 1.98 to 2.02 s apart on the Mac's clock, which agrees with 120 MHz to about 1 percent (no closer check was made); 256 kB flash, 36 kB RAM (`c2000-launchpad/README.md`) |
| Debugger | Onboard XDS110 probe, 2-pin cJTAG (`c2000-launchpad/README.md`) |
| Console | SCI-A on GPIO28 (RX) and GPIO29 (TX), 115200 8N1, through the probe's serial port (`board/hw.c`) |
| Storage | 7,680 words of RAM (15.0 kB, `.diskbuf`), one octet per word; no wire, no external part (`logs/size.txt`, `logs/sections.txt`) |

## Storage model

The block device is an array of 16-bit words that only ever holds 0 to 255. One word is one octet of the disk. Numbers inside the library are plain numbers; packing to little-endian octets (fields) and big-endian octets (tags) happens where the library meets the block device. That makes the dump a standard littlefs image.

The geometry is read and program size 16, block size 256, 30 blocks, cache 64, lookahead 8, `block_cycles` 500, no malloc, no debug or assert output. The block device has its own RAM area `RAMLS_B` of 7,936 words (15.5 kB) in the link file (`board/f2800137_littlefs.cmd`), so 30 blocks of 7,680 words (15.0 kB) fit and 32 blocks of 8,192 words (16.0 kB) would not. The chip's RAM in `RAMLS0` plus `RAMLS1` is 16,376 words (32.0 kB), large enough for 32 blocks; the link file would need a bigger area.

## Ten-minute path

1. Back up the flash, from the repository root with the board connected: `python3 tools/frl/frl.py backup --board f2800137 --probe <probe serial>` (the serial number that `python3 tools/frl/frl.py detect` prints; `frl` is that script). It reads the flash twice and compares the reads; copy the `main-flash.bin` it writes to `ports/littlefs-c2000/out/bak/` (make the folder first) (`logs/flash-and-backup.txt`, which calls the copy `before1.bin`).
2. Build: `cd ports/littlefs-c2000 && bash build.sh`. You should see `compiler warnings: 7` and `f2800137 littlefs flash_used_words=24148` (the 7 are unused endian helpers, `logs/build-warnings.txt`, `logs/size.txt`).
3. Check the image: `python3 ../../tools/preflight_image.py f2800137 out/lfs.out`. You should see `SAFE: no check fired` as its last line (`logs/preflight-fixed-tool.txt`).
4. Install pyserial for the Python that `flash_run.sh` uses to run `python3 host/capture.py` (`/usr/bin/python3`, or the one named in `PY=`): `/usr/bin/python3 -m pip install pyserial`. CCStudio must be installed in the default folder under `/Applications/ti`. Write the image and capture one run: `PROBE=<probe serial> bash flash_run.sh out/run1.txt out/run1.img`. It builds, makes the flash image, runs preflight, writes the flash with `host/flash.js`, resets and records the console. You should see `SAFE: no check fired`, `verifyBinaryProgram: ok`, `readback equal to image` and `LITTLEFS CHECK: PASS (88 checks passed, 0 failed)` (the run logs are `logs/run1.txt` to `logs/run3.txt`).
5. Mount the dump on the Mac: `cc -o out/mount_check host/mount_check.c ../../third-party/littlefs/lfs.c ../../third-party/littlefs/lfs_util.c -I ../../third-party/littlefs`, then `out/mount_check out/run1.img out/run1.txt`. You should see `MAC MOUNT: PASS (14 entries listed, 2905 octets compared, 0 differences)` (`logs/mac-step-check.txt`).
6. To restore the board, write the backup back and compare the read-back: `FRL_PROBE=<probe serial> <CCStudio folder>/ccs/scripting/run.sh host/flash.js "$PWD/out/bak/main-flash.bin" "$PWD/out/bak/restore-readback.bin" && cmp out/bak/main-flash.bin out/bak/restore-readback.bin`, run from this folder. The two file paths must be absolute: with relative paths the runner stops with `Error: Unable to open file: out/bak/main-flash.bin` (seen on the sibling port, `../nanomodbus-c2000/logs/reader-steps-check.txt`). You should see `verifyBinaryProgram: ok` and no output from `cmp` (`logs/restore.txt` shows a restore of this port's backup with `verifyBinaryProgram: ok` and equal sha256).

## One-command build

`bash build.sh` copies `lfs.c`, `lfs.h`, `lfs_util.c` and `lfs_util.h` from `third-party/littlefs` into `out/lfs`, applies `patches/c28x.patch` and builds `out/lfs.out`. `NOPATCH=1` builds the stock source (control 1); `NOPATCH=1 NAIVE=1` adds only the two missing typedefs (control 2). It never touches a board. Build time was not recorded.

## What was measured

| What | Number | Conditions | Level | Source |
|---|---|---|---|---|
| Checks | 88 of 88, in each of 3 resets | image's own lines on SCI-A | measured | `logs/run1.txt` to `run3.txt` |
| Power-cut sweep | 120 cuts: 95 kept the new version, 25 the old, 0 neither, 0 failed to mount | in software, the block device refuses every program and erase call after the N-th (N = 1 to 60), then again for N = 1 to 60 with the first refused program call also writing its first half; a 700 octet file is rewritten each time and the file system is mounted cold afterwards (library state wiped, RAM image kept) | measured | `logs/run1.txt` to `run3.txt`, `board/main.c` |
| Mac mount of the dump | 14 of 14 entries, 2,905 octets compared, 0 differences | unmodified littlefs v2.11.3 on the Mac; same image CRC 28075b05 as the board sent; all 3 dumps identical, 7,680 octets each | measured | `logs/mac-mount.txt`, `logs/images-compared.txt` |
| Flash | 47.2 kB (flash_words=24148) | `-O2`; includes 88 words of driver code that is loaded from flash and run from RAM; littlefs's own objects (`lfs.obj` 11,764 words of code (23.0 kB) and 409 of read-only data, `lfs_util.obj` 42 and 32) are 12,247 words (23.9 kB); the test firmware is the rest | measured | `logs/size.txt`, `logs/sections.txt` |
| RAM | 20.1 kB (ram_words=10280) | block device 7,680 words (15.0 kB), stack the linker reserves 2,048 words (4.0 kB), `.bss` 452, `.data` 12, and the 88 words of code run from RAM (`.TI.ramfunc`) | measured | `logs/size.txt`, `logs/sections.txt` |
| Stack in use | 1,504 of 2,048 words (4.0 kB) | stack painted with `0xA5A5`, scanned after the whole run (`board/main.c`) | measured | `logs/run1.txt` to `run3.txt` |
| Write 1,000 octets | 2,316 us | create, write, close; median of 8; CPU timer 1 at 120 MHz | measured | `logs/run1.txt` to `run3.txt` |
| Read 1,000 octets | 1,014 us | open, read, close | measured | same |
| Unmount plus mount | 451 us | small file system | measured | same |
| Format | 767 us | 30 blocks | measured | same |
| Other operations | stat 720 us, rename 2,195 us, append 16 octets 2,260 us, remove 892 us, mkdir 1,594 us | same | measured | same |
| Stock source | does not build | 66 errors in `lfs.c`: `identifier "uint8_t" is undefined` | measured | `logs/control-stock.txt` |
| Stock source plus typedefs | builds with 0 warnings, fails at the first call | `format returned -28`, `mount returned -84`, 1 of 3 checks passed | measured | `logs/control-naive-run.txt` |
| Patch | 53 hunks, 2 files | counted in the patch; the patched `lfs.obj` has 11,764 words of code (23.0 kB), the typedef-only one 11,890 (23.2 kB), so 126 words smaller | computed | `logs/patch-hunks.txt`, `logs/sections.txt`, `logs/sections-naive.txt` |

All 3 runs printed the same timings, stack figure and power-cut counts. Rows are in `RESULTS-ROWS.csv`. `EXPECTATION.txt` holds the predictions: a standard image, a failing control, mount 0.3 to 1.5 ms, write 2 to 8 ms, read 0.5 to 2 ms and format 1 to 5 ms. Its addendum lists each miss: the geometry (30 blocks, not 32), the check count (88, not 89), the flash and RAM sizes and a format time under the range.

## What the fix costs

The library assumes an 8-bit `char` in these places, all patched. Logs show the missing typedef (`logs/control-stock.txt`), the missing byte-order macros (`logs/compile-probes.txt`) and `sizeof` counting words (`logs/control-naive-run.txt`); the other three rows come from reading `lfs.c`; no failing run of those three was saved:

| Place | What goes wrong on a 16-bit char |
|---|---|
| Missing `uint8_t` and `int8_t` | the stock source does not compile |
| `lfs_fromle32`, `lfs_tobe32` and the like | `__BYTE_ORDER__` is undefined, so the byte-pointer fallback runs; with 16-bit chars it reads words, not octets |
| `sizeof` used as an on-disk size | counts words: 2 where the format has 4 |
| Native structs written or read as buffers (ctz pair, tail pair, move state, superblock, fcrc) | the buffer is words, the disk wants octets |
| `(int8_t)` cast in `lfs_tag_splice` | does not sign-extend |
| CRC tag mask and `1 << skip` | a mask that assumed 8 bits; `1 << skip` shifts a 16-bit `int` |

The patch packs and unpacks at the block device boundary (new `lfs_oct_*` helpers). Flash cost: none, the patched `lfs.obj` is smaller than the typedef-only one (`logs/sections.txt`, `logs/sections-naive.txt`). `lfs_util.c` is unchanged.

## Limits

- RAM block device only. Nothing survives a power cycle, and the chip's flash was not used as a block device, so flash erase and program rules were not exercised.
- The power cuts are simulated in software (a refused or half-done program call). No real power loss was tried.
- The reverse direction (an image written by the Mac mounted on the chip) was not tried.
- Wear levelling was not measured.
- The cause inside control 2 (which of the places above fails first) was not isolated.

## If you see this

- `error: identifier "uint8_t" is undefined`: the stock source on cl2000; build with `bash build.sh` (`logs/control-stock.txt`).
- `format returned -28` then `mount returned -84`: the library is unpatched (`logs/control-naive-run.txt`).
- `REFUSE (c) segment run range 0x00008000-0x0000d288 is outside this chip's flash and SRAM`: an old copy of the preflight tool; update `tools/preflight_image.py` (FAQ, `logs/preflight.txt`).
- `Error: Module Closed` on a write or reset: another script is using CCStudio's scripting host (`logs/flash-and-backup.txt`).
- `Error: Unable to open file: out/bak/main-flash.bin` from the restore command: give `host/flash.js` absolute paths (step 6).
- `cut 1/4294967291`, `LFS_ERR_NOSPC (-28)` on a file that should fit, or `-2` after a fill: faults of the test firmware, not of the library (`logs/dev-first-run.txt`, `logs/dev-second-run.txt`).

More in `FAQ.md`.

## Where these facts come from

Every number is a line in `logs/`. The backup read twice identical (sha256 338feba16c599500 and the rest in `logs/flash-and-backup.txt`) and the restore read back equal (`logs/restore.txt`). The linker figures are in `logs/sections.txt`; the linker map itself is not tracked. `logs/reader-steps-check.txt` holds the backup hash (step 1), the write and run (step 4), the Mac mount (step 5) and the restore (step 6), each run with the scripts as they are in this folder. `logs/dev-first-run.txt` and `logs/dev-second-run.txt` hold runs of test firmware with the three test faults listed in the last entry of the list above. The CPU clock comes from `logs/clock.txt`. Source of the library: `third-party/littlefs` (BSD-3-Clause), unmodified.

## Next step

Point the block device at the chip's flash so files survive a power cycle (see Limits). To apply the same 16-bit-char fixes to another library, read the [nanomodbus-c2000 port](../nanomodbus-c2000/README.md).
