# USB DFU bootloader on the LP-MSPM0G5187

An 11.1 kB TinyUSB bootloader and a 9.8 kB application run on the LP-MSPM0G5187 LaunchPad development kit. `dfu-util` 0.11 on a Mac detached the application, downloaded three images, refused two bad files, survived an interrupted download and read an image back. Each of 3 runs passed 26 of 26 checks (`logs/dfu-proof-3runs.txt`). Status: **works** on one board and host.

> Disclosure: Fox Red Labs is a lab run by a TI employee on personal time. Contributors' projects are their own. Not affiliated with, sponsored by, or endorsed by Texas Instruments or any other manufacturer.

Terms: [docs/vocab.md](../../docs/vocab.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md), [TinyUSB port](../tinyusb/README.md). 1 kB = 1,024 bytes. **DFU** is the USB Device Firmware Upgrade class; **runtime** is the application's interface, **DFU mode** the bootloader's.

## What a product engineer gets

- A bootloader of 11.1 kB flash (69 percent of the 16 kB reserved) and 2.7 kB RAM (`logs/size.txt`).
- A CRC32 in the update file: a flipped byte or a missing tail is refused.
- In 3 runs over USB: 9.8 kB in 1.17 to 1.18 s, 111.0 kB in 2.53 to 2.56 s, 111.0 kB read back in 6.35 to 6.38 s.

## Layout

| Flash | Use |
|---|---|
| 0x00000 to 0x03FFF | bootloader (16 kB) |
| 0x04000 to 0x1FBFF | application, 111.0 kB maximum, vector table first |
| 0x1FC00 to 0x1FFFF | image record, written only after the CRC32 check passes |

At reset the bootloader starts the stored image, or stays in DFU mode when there is no valid image or the application left a magic word in the last 16 bytes of RAM. A download erases the record first, then one 1 kB sector per block; it then checks the trailer and CRC32, writes the record, waits 300 ms and resets. The update file is the application plus a 16-byte trailer of four words: `FRLI`, payload length, CRC32 (zlib), version (`host/mkdfu.py`).

## What was shown

Three runs of `host/dfu_proof.sh` (`logs/dfu-proof-3runs.txt`; raw `dfu-util` output in `logs/dfu-util-*-run<N>.txt`). Per-run numbers: [RESULTS.md](RESULTS.md).

| Check | Result |
|---|---|
| `dfu-util -l` lists the runtime interface 0xCAFE:0x4010 and, after detach, the DFU interface 0xCAFE:0x4011 | yes |
| Detach from the running application (`dfu-util -e`) | bootloader enumerates 0.56 to 0.78 s later (15 detaches) |
| Download of two 9.8 kB files (`-D`) | "Download done", manifest status 0, new version on the serial port |
| Download of a 111.0 kB file (99.96 percent of the slot) | same result |
| File with one flipped payload byte | `status(7) = Programmed memory failed verification`; the bootloader stays |
| File cut to 6 kB | `status(2) = File is for this device but fails some vendor-specific test`; the bootloader stays |
| `dfu-util` killed during the 111.0 kB download (after 54 to 59 kB), then a reset | the bootloader enumerates; a full download afterwards runs the application |
| Upload (`-U`) of the 9.8 kB and 111.0 kB images | equals the downloaded file, byte for byte |

Driven from the debug probe, the bootloader's functions passed 29 of 29 checks in each of 3 runs, at 7.65 to 9.12 ms per 1 kB block, the 6 kB cut-file block included (`logs/probe-dfu-test.txt`).

## What this does not show

- Windows, Linux, a hub, or a power cut mid-download.
- Signed or encrypted images: CRC32 catches corruption, not tampering.
- Why read-back runs near 17 kB/s against 73 kB/s for download.
- The ROM bootstrap loader route or DFU boot mode on PA18. No NONMAIN, BCR or BSL configuration was written.
- The 111.0 kB file is the 9.8 kB application plus random filler: it shows transfer and storage at slot size, not a program that size.

## Run it

Needs the MSPM0 SDK 2.11.00.07 and TI Arm Clang 5.1.1.LTS (`logs/size.txt`), SysConfig 1.28.0 (`build.sh`), `ports/tinyusb`, UniFlash 9.6.0, a debug-probe `.ccxml`, `dfu-util` 0.11 and xPack OpenOCD 0.12.0+dev-02228-ge5888bda3-dirty (`logs/ocd-reset-interrupted-run1.txt`). Run commands from `ports/usb-dfu-g5187/`.

1. Build: `./build.sh boot`, then `APP_VERSION=1 ./build.sh app` and `APP_VERSION=2 ./build.sh app`. `logs/size.txt` shows bootloader `11336 0 2724` (text, data, bss in bytes), application v1 `10056 0 1669`.
2. Make the files, all with `--out-dir out/dfu`:
   - Version 1 (also writes `out/dfu/full-v1.bin`, which step 3 flashes): `host/mkdfu.py --boot out/boot/boot.bin --app out/app-v1/app.bin --version 1 --out-dir out/dfu`.
   - Version 2: the same with `--app out/app-v2/app.bin --version 2`; add `--corrupt-byte 3000` for the flipped-byte file, or `--truncate 6144` for the cut file, one per run.
   - Version 3, the large file: `{ cat out/app-v1/app.bin; head -c 103544 /dev/urandom; } > out/big.bin`, then `host/mkdfu.py --boot out/boot/boot.bin --app out/big.bin --version 3 --out-dir out/dfu`. It prints `app-v3.dfu: 113616 bytes, payload 113600` (`logs/make-big-file.txt`).
   - `host/dfu_proof.sh` needs `app-v1.dfu`, `app-v2.dfu`, `app-v3.dfu`, `app-v2-corrupt.dfu` and `app-v2-trunc.dfu` in `out/dfu/`.
3. Write the first image once with the probe (all of main flash: back up first): `host/flash.sh out/dfu/full-v1.bin <ccxml for your debug probe>`. It ends with `Success`. Then `dfu-util -l` shows `Found Runtime: [cafe:4010]`.
4. Update: `dfu-util -d cafe:4010 -e`, then `dfu-util -d cafe:4011 -a 0 -D out/dfu/app-v2.dfu`. You see `Download done.` and `dfuMANIFEST, status(0)`, then `unable to read DFU status after completion (LIBUSB_ERROR_NO_DEVICE)` (see the FAQ). Read back: `dfu-util -d cafe:4011 -a 0 -U back.dfu` ends with `Upload done.` and `Received a total of` the file size, 9.8 kB for version 1 (`logs/dfu-util-upload-run1.txt`).
5. The whole proof: `host/dfu_proof.sh <serial port> <probe serial> 3`. `<serial port>` is the LaunchPad kit's backchannel UART (`ls /dev/cu.usbmodem*`), where the application prints ticks. `<probe serial>` is the debug probe's serial, used for the reset after the interrupted download. The board must run either application; the script writes `logs/dfu-util-*`. Output: one `PASS` line per check, then `run 1: 26 of 26 checks passed`, per run.

## FAQ

**The application starts but does not enumerate; the program counter reads 0x000040c0.** The jump left PRIMASK set, so SysTick and the USB interrupt never run (suspected; `reg primask` reads 1 with the fault, `logs/exp-masked-jump.txt`; the experiment build `FRL_JUMP_MASKED` in `board/boot_main.c` masks interrupts before the jump). Leave PRIMASK at 0 across the jump.

**The image ticks but the Mac lists no USB device.** The tick line says `usb=not-configured` (`logs/exp-no-usb-init.txt`): the USB stack is not configured.

**After a flash the Mac shows product 0x4011.** The bootloader refused the image (`logs/exp-corrupt-at-boot.txt`).

**`dfu-util -D` ends with `LIBUSB_ERROR_NO_DEVICE`.** Suspected: the chip resets before `dfu-util` makes its last status read (`logs/dfu-util-download-v1-run1.txt`; the bootloader waits 300 ms before it resets). Read the `Download done` line, not the exit status. A refused file ends with `dfuERROR`.

**SysConfig stops with "USBFLL must be enabled when used as USBCLK Source".** Keep the USB FLL enabled (`logs/exp-no-usb-fll-sysconfig.txt`).

## Limits

One board, one Mac, `dfu-util` 0.11. The USB ids (vendor 0xCAFE, products 0x4010 and 0x4011) are test values: change `FRL_USB_VID` and the product ids in `board/layout.h` before you ship. One image slot (a failed download leaves no application), CRC32 only. A corrupt bootloader needs the probe; writes below 0x4000 are refused in code.

Upstream: `third-party/tinyusb` commit `40f7a5c` (MIT), unedited.
## Where these facts come from

Measured 2026-12-14 on one LP-MSPM0G5187 with the tools named under "Run it". Main flash (128 kB, sha256 f09c5d6f9c4136a5, `logs/backup-before.txt`) was backed up first and restored after, with a read-back equal to the backup (`logs/restore-compare-2.txt`).
