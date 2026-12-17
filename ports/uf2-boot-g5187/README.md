# UF2 bootloader on the LP-MSPM0G5187: copy a file to the board's drive

A 15.9 kB bootloader makes the LP-MSPM0G5187 LaunchPad development kit show a USB drive named `G5187BOOT`. `cp app.uf2 /Volumes/G5187BOOT/` on a Mac programs the application and the board starts it. Status: **works with `cp` in a terminal, on one board and one Mac.** Not run: a Finder drag, Windows, Linux, a USB hub, a power cut during a copy, a button double-tap (not built).

Proof, 12 copies (3 runs, two files each, all passed), with a 3 s quiet period: a 3 kB `.uf2` file (6 blocks, 1.5 kB of image) went from `cp` to the new application's first serial line in 3.06 to 3.11 s, a 100 kB image (400 blocks, a 200 kB `.uf2` file) in 5.25 to 5.28 s (`logs/proof-small-run.txt`, `logs/proof-big-run.txt`). With the default 300 ms quiet period the 3 kB `.uf2` file took 0.37 to 0.40 s (6 copies, `logs/exp-delay300-run.txt`).

> Disclosure: Fox Red Labs is a lab run by a TI employee on personal time. Contributors' projects are their own. Not affiliated with, sponsored by, or endorsed by Texas Instruments or any other manufacturer.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md), [TinyUSB port](../tinyusb/README.md), [USB DFU port](../usb-dfu-g5187/README.md). 1 kB = 1,024 bytes. **UF2** is Microsoft's file format of 512-byte blocks that each say where their bytes go ([github.com/microsoft/uf2](https://github.com/microsoft/uf2)). **Family id** is the 32-bit number in each block that names the chip family. **Quiet period** is the wait between the last block and the reset into the new application. **Boot reset** (`DL_SYSCTL_RESET_BOOT`) resets the whole chip, RAM included; a software reset (`NVIC_SystemReset`) does not. **Record** is the 32-byte entry in the last flash sector that makes the application valid. **Vector table** is the application's first words: its stack pointer and start address. **FAT16** is the drive's file system. **NONMAIN** is the flash area that holds boot settings ([vocab](../../docs/vocab.md)). **Backchannel** is the serial port on the probe's USB cable. **OpenOCD**, **UniFlash** and **SysConfig** are in the vocabulary page.

## What a product engineer gets

- Bootloader: 15.9 kB of flash (99.3 percent of the 16 kB reserved) and 5.6 kB of RAM, 2 kB of it stack (`logs/size.txt`, built with `-Oz`).
- Write rate: 53.4 to 53.6 kB/s inside the bootloader over 400 blocks, 6 copies (`logs/proof-big-run.txt`). 91 percent of that time is the flash erase, program and verify code.
- Three files refused with the bootloader still running: address 0x0, NONMAIN, wrong family id (`logs/refuse-*.txt`).
- Portable parts with a host test: `uf2lib/uf2.c` (block parser, address filter, transfer session) and `uf2lib/uf2fs.c` (the FAT16 volume). 89 host checks pass: 65 for the parser, filter and session, 12 for the FAT volume, 12 for `make_uf2.py` (`logs/host-tests.txt`).

## Layout and entry rule

| Flash | Use |
|---|---|
| 0x00000 to 0x03FFF | bootloader (16 kB) |
| 0x04000 to 0x1FBFF | application, 111.0 kB maximum, vector table first |
| 0x1FC00 to 0x1FFFF | record: magic, length, CRC32, family id, transfer statistics |

At reset the bootloader jumps to the application when the record is valid (family id, length, CRC32 of the stored bytes, vector table inside RAM and the application) and the application did not ask for the drive. The application asks by writing `0x42F20B01` to `0x20207FF0` (the last 16 bytes of RAM, kept out of the linker's RAM) and resetting. With no valid application the drive stays up.

A block is written only if its family id matches, its payload is 8 to 472 bytes in a multiple of 8, and `uf2_addr_check` accepts it as inside `0x4000` to `0x1FC00` and clear of the bootloader's sectors, NONMAIN and the record. NONMAIN is taken as `0x41C00000` for 512 bytes (`board/layout.h`). The address comes from `docs/arrivals/mspm0g5187.md` (BCR at 0x41C00000, BSL configuration at 0x41C00100); the 512-byte size is what the backup tool read (`logs/backup-before.txt`), and no TI document number for it was found. Each 1 kB sector is erased when a block first touches it, each block is programmed in 8-byte words and read back, and the record is erased at the first accepted block. When all `numBlocks` distinct blocks have arrived the record is written and the quiet period starts.

**Family id** `0xA691D60D` is this lab's provisional value. It is not in Microsoft's public family list. A tool that checks the family needs it passed: `host/make_uf2.py app.bin --family 0xA691D60D` (its `--help` lists `--base`, `--family`, `--block` and `--info`). Someone else may register the same number later.

## Before you flash

Step 4 below writes a bootloader at 0x0 and replaces everything in main flash, your program included. Back the board up first, from the repo root:

    python3 tools/frl/frl.py detect
    python3 tools/frl/frl.py backup --board mspm0g5187 --probe <probe serial>

The backup folder holds main flash and NONMAIN, each read twice (`docs/frl.md`). To go back: `python3 tools/frl/frl.py restore "<backup folder>" --probe <probe serial>`. It writes main flash only and reads it back to compare. The restore of this run matched its backup (`logs/restore.txt`). A corrupt bootloader needs the probe to fix.

## What was shown

Each run of `host/run_all.sh`: the drive mounts, `cp alpha.uf2` is followed by `UF2-APP alpha start` on the backchannel, the application asks for the bootloader after 6 s, the drive comes back, `cp bravo.uf2` is followed by `UF2-APP bravo start`.

| Measure | 3 kB `.uf2` file (6 blocks, 1.5 kB of image) | 100 kB image (400 blocks, 200 kB `.uf2` file) |
|---|---|---|
| `cp` start to the first line, 3 s quiet period | 3.06 to 3.11 s | 5.25 to 5.28 s |
| the same, 300 ms quiet period | 0.37 to 0.40 s | not run |
| `cp` returns after | 0.07 to 0.15 s | 2.17 to 2.22 s |
| first to last block inside the bootloader | 23 to 24 ms | 1,862 to 1,869 ms |
| write rate | 52 to 54 kB/s | 53.4 to 53.6 kB/s |

The 3 s rows are the build with `FRL_RESET_DELAY_MS` at 3000; the logs do not record the build line, and their banner times (3.06 s and 0.37 s) show which wait each run had. The 100 kB images are the 1.4 kB program plus random filler: they show transfer and storage at that size, not a program that size. The rate counts from the end of the first block; the figure for the 3 kB `.uf2` file rests on five blocks. The volume passes `fsck_msdos -n` on a file image (`logs/fsck-msdos-image.txt`).

Refusals: the file is copied, `cp` returns 0, and the drive and the bootloader's USB id are still there with no application output after the wait (`logs/refuse-bad-boot-refuse.txt`, `-bad-family-`, `-bad-nonmain-`; each ends `RESULT: PASS (file refused, bootloader still running)`). The bootloader's flash 0x0000 to 0x3EFF reads back equal to `boot.bin` (`logs/refuse-bootloader-readback.txt`) and the application's record is untouched (`logs/refuse-record-intact.txt`).

## What you see on a Mac

The drive disappears when the board resets after the last block. The proof script ran `sync` and `diskutil unmount` right after each `cp` and retried for up to 8 s. The count is the copies in which that unmount finished before the application's first line: 0 of 6 with a 300 ms quiet period (`logs/exp-delay300-run.txt`), 5 of 6 with 3 s (`logs/exp-delay3000-run.txt`), and 7 of 12 in the proof runs (5 of 6 small, 2 of 6 for the 100 kB image; the cause was not measured). A run that fails prints `Unmount failed for /Volumes/G5187BOOT`. macOS showed `Disk Not Ejected Properly` notices on screen during these runs; they were not logged or counted per copy, so the counts say only whether an unmount happened first. The 3 s wait costs 2.7 s more from `cp` to the first line.

## Run it

Needs MSPM0 SDK 2.11.00.07, TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, `ports/tinyusb`, UniFlash 9.6.0, xPack OpenOCD 0.12.0+dev-02228-ge5888bda3-dirty, Python 3.13.18 and Apple clang 17.0.0 on macOS 26.5.1 (`logs/tool-versions.txt`). Run from `ports/uf2-boot-g5187/`.

1. Host tests. You should see `65 of 65 checks passed`, `12 of 12 checks passed`, `12 of 12 checks passed`:
   `cc -std=c99 -Wall -Wextra -Iuf2lib test/test_uf2.c uf2lib/uf2.c -o out/t && out/t`; the same with `test/test_uf2fs.c uf2lib/uf2.c uf2lib/uf2fs.c`; `python3 -I test/test_make_uf2.py`.
2. Build. `./build.sh boot` gives the default 300 ms quiet period. For the 3 s numbers use `EXTRA_DEFS=-DFRL_RESET_DELAY_MS=3000 ./build.sh boot`. Then `APP_NAME=alpha REQUEST_AFTER_S=6 ./build.sh app`, and the same with `bravo`. Each ends `built ...` and `opt=-Oz bin_bytes=...`.
3. Make files: `python3 host/make_uf2.py out/app-alpha/app.bin -o out/uf2/alpha.uf2`. `--base 0` or `--family 0x12345678` makes the files that must be refused.
4. After the backup above, pad the bootloader to 128 kB and write it. The ccxml is the repo's `tools/frl/ccxml/mspm0g5187_xds110.ccxml` with your serial in place of `{SERIAL}`:
   `python3 -c "b=open('out/boot/boot.bin','rb').read();open('out/full-boot.bin','wb').write(b+b'\xff'*(131072-len(b)))"`
   `sed 's/{SERIAL}/<probe serial>/' ../../tools/frl/ccxml/mspm0g5187_xds110.ccxml > out/target.ccxml`
   `host/flash.sh out/full-boot.bin out/target.ccxml`. It ends `Success` and the drive `G5187BOOT` mounts.
5. Unmount before any reset: `cp out/uf2/alpha.uf2 /Volumes/G5187BOOT/`, then `diskutil unmount /Volumes/G5187BOOT`. The application prints `UF2-APP alpha start` at 115200 baud. Or run `host/run_all.sh <serial port> <probe serial>`; it ends `RESULT: PASS`.

Next: copy your own application's `.uf2` (linked at `0x4000`) the same way.

## If you see this

- **Serial output is garbled after the bootloader starts the application.** Suspected: the application ran with the 80 MHz clock the bootloader had set, after a software reset. Observed: 89 bytes of noise on the port from a program that prints plain text (`logs/exp-uart-garbled-after-sysrst.txt`; the log has no duration). With a boot reset at the end of the transfer the lines were clean in all 12 copies. The log also holds two register reads (`0x400b0204`, `0x400b0100`); they were read and not interpreted.
- **`cp` returns 0 and nothing happens.** The file was refused or its family id is wrong; refusals are silent on the drive. The bootloader counts them in `gFrlU` (`boot.map`).
- **The drive does not appear after an earlier `diskutil unmount`.** Run `diskutil mount G5187BOOT`; `host/uf2_proof.py` does this when the bootloader's USB id is present and the volume is not.
- **The write loses every second word.** Two flash program commands in a row without waiting drop words (`ports/chibios-mspm0`); `settle()` in `board/boot_main.c` waits.

More lines for the board's FAQ are in `BOARD-DOC-LINES.md`.

## Known limits

Read from `uf2lib/uf2.c` and `board/boot_main.c`; not tested on a board unless a log is named.

1. The record is erased at the first accepted block (`boot_main.c:84`). A transfer cut or aborted after that leaves no valid application and the board stays in the bootloader; the old application is not kept. A new file starting at block 0 begins again. A file refused before any block is accepted leaves the application as it was (`logs/refuse-record-intact.txt`).
2. The record is four 8-byte words (`boot_main.c:116`). A power cut between them should fail the CRC check; not tested.
3. After one file completes, blocks of a second file are dropped until the reset (`uf2.c:72`).
4. The duplicate check goes by block number only, and compares flash at the new block's own address (`uf2.c:85`).
5. A sector no block touches keeps its old bytes, and the CRC covers the range up to the highest block (`boot_main.c:115`).
6. Only three refusals ran on the board (address 0x0, NONMAIN, wrong family). Straddling, wrapped, record-sector, data-flash and RAM addresses are host tests only (`test/test_uf2.c`).
7. The readback covered 0x0000 to 0x3EFF; the image ends at 0x3F87, so the last 0x88 bytes were not read back.

Signed images are not supported (CRC32 catches corruption, not tampering). The USB ids (vendor 0xCAFE, product 0x4020) are test values: change `FRL_USB_VID` and `FRL_USB_PID` in `board/layout.h` before shipping.

## Source and license

The lab's files here carry `SPDX-License-Identifier: BSD-3-Clause`, including the two `.syscfg` files. The image is built from `third-party/tinyusb` at commit `40f7a5c5` (MIT, `third-party/tinyusb/LICENSE`), unmodified, plus the patch `ports/tinyusb/patches/musb-mspm0g518x.patch`. `ports/usb-dfu-g5187` (layout, jump, flash-write code), `ports/tinyusb` (board layer) and `ports/chibios-mspm0` (the dropped-word finding) are reused. `make_uf2.py` follows the UF2 format description at the URL above.

Measured 2026-12-14 on one LP-MSPM0G5187. Main flash (sha256 f4bee8e0ca766c34) was backed up first and restored after, with a matching read-back (`logs/backup-before.txt`, `logs/restore.txt`).
