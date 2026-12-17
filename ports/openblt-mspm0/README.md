# OpenBLT bootloader on the LP-MSPM0G5187: a new MSPM0 target, updated with OpenBLT's own host tool

Terms: [vocab](../../docs/vocab.md). Board: [FAQ](../../mspm0g5187/FAQ.md) and [AGENTS.md](../../mspm0g5187/AGENTS.md). 1 kB = 1,024 bytes. **OpenBLT** is an open-source bootloader; **BootCommander** is its command-line host tool; **XCP** is the protocol it uses to carry an update. An **S-record** (`.srec`) is a text file format for firmware images. The **backdoor** wait is the time after a reset in which the bootloader listens for a host before it starts the program. **BSL** and **BCR** are TI's ROM bootloader and its boot-configuration region.

## What a product engineer gets

[OpenBLT](https://github.com/feaser/openblt) (GPL-3.0 or later, or a commercial license) has about 25 targets, most of them STM32 families, and none for MSPM0. This port adds the target `ARMCM0_MSPM0` (made from OpenBLT's `_template`), a demo bootloader and application for the LP-MSPM0G5187, and a Mac proof that drives BootCommander. The bootloader is 7.3 kB of flash and 2.4 kB of RAM. A 2.3 kB application downloads in 0.49 s and a 50.3 kB one in 5.9 s over the LaunchPad kit's serial port at 115,200 baud, and an interrupted download leaves the bootloader in control.

| Proof | Result | Log |
|---|---|---|
| Two application versions downloaded in turn, each confirmed by its console line | 2 of 2 in each of 3 runs | `logs/run1.txt` to `run3.txt` |
| Download cut mid-transfer (BootCommander killed after 2.5 to 2.6 s), then a new download on the same bootloader | 2 of 2 cases in each of 3 runs: with no reset, and after a reset in which the half-written image did not start | same |
| Checks in one run | 10 of 10, in each of 3 runs | same |
| Erase and program time, counted on the chip | 2.56 ms per 1 kB sector; 65.3 us per 8-byte word | `logs/run1.txt` |
| Download of 50.3 kB | 5.90 s (5.896, 5.896, 5.905), of which 0.47 s is flash | same |
| Download of 2.3 kB | 0.49 to 0.50 s; the first download of run 1 took 0.90 s, not explained | same |
| Start-up | 1,000.010 ms from timer start to jump (the 1,000 ms backdoor wait plus 10 us). Mac time from reset to first console byte 0.998 to 0.999 s in 9 of 9, 11 to 32 ms below the 1.010 to 1.030 s expected (`EXPECTATION.txt`); the reset call may return before the chip leaves reset (suspected, not checked) | same |

The proof logs label sizes in 1,000-byte kB: 51.5 kB there is the 50.3 kB here (the byte counts are in `logs/size.txt`); 2.4 kB there is 2.3 kB here.

Every number with what it does not show: [RESULTS.md](RESULTS.md).

## Layout

The bootloader sits at 0x0 to 0x1FFF (the debugger writes it). The 120 kB application sits at 0x2000 to 0x1FFFF (the bootloader writes it in 1 kB sectors). The word after the application's 48-word vector table, at 0x20C0, holds OpenBLT's checksum, reserved by a one-word section `.blt_cs` that `build.sh` places in the linker file. The bootloader programs the first 512-byte block last, so a download that stops early leaves the checksum erased and the bootloader refuses to start the program. The checksum shows a complete write, not the image contents.

The target `Target/Source/ARMCM0_MSPM0` has `cpu.c` (jump to the application), `flash.c` and `flash.h` (template driver, 512-byte block, 64-bit word program loop with read-back), `flash_hw.c` and `flash_hw.h` (the two SDK flash calls, timed with SysTick), `nvm.c` and `types.h` (template, names changed), `rs232.c` (XCP over the SysConfig UART, polled), `timer.c` (polled SysTick millisecond timer) and `blt_info.h` (64 bytes at the end of RAM for the application). The part has one 128 kB flash bank, so the SDK's `...FromRAM` calls run the flash command from a RAM function; this lets the bootloader write the bank it runs from, as in [uart-update-mspm0](../uart-update-mspm0/README.md).

## Steps

**Warning: steps 4 and 5 erase flash.** `flash.sh` erases main flash from 0x0 to 0x1FFF, and each download erases the application sectors it writes (0x2000 to 0x1FFFF). The program that was on the board is gone. Step 1 saves main flash to `main-flash.bin`; step 6 (`restore.sh`) writes it back and prints `MATCH` when a read-back agrees. If an image leaves the board in a reset loop, the [board FAQ](../../mspm0g5187/FAQ.md) has the wait-for-debug recovery. Nothing here writes NONMAIN or does a mass erase.

You need TI Arm Clang 5.1.1.LTS, SysConfig 1.28.0, MSPM0 SDK 2.11.00.07 (`TICLANG_ARMCOMPILER`, `SYSCFG_TOOL`, `MSPM0_SDK_INSTALL_DIR`), DSLite from UniFlash 9.6.0 (`DSLITE`), xPack OpenOCD 0.12.0-7 (`OCD`), TI's `xds110reset` (`XDS110RESET`; it has no version option), Apple clang 17.0.0, libusb 1.0.30, and Python 3.9.6 with pyserial 3.5. The runs used macOS 26.5.1 and BootCommander 1.07.00 (`logs/versions.txt`). Run from this folder.

1. Back up main flash: `python3 ../../tools/frl/frl.py backup --board mspm0g5187 --probe <probe serial>`. It prints `backed up to <backup folder>`; that folder must hold `main-flash.bin` of 131,072 bytes (128 kB). Step 6 takes this folder.
2. `bash host/build_host.sh ../../third-party/openblt <folder for BootCommander>` builds BootCommander from the unchanged upstream sources; `<folder>/BootCommander` exists afterwards.
3. `OUTDIR=<scratch> bash build.sh` writes `bl.out` and `app_v1.srec` to `app_v3.srec` (v3 carries 48 kB of padding) into `<scratch>`, and the sizes to `logs/size.txt`. `BACKDOOR_MS` sets the backdoor wait (default 1000).
4. `bash flash.sh <scratch>/bl.out <probe serial>` prints `Program verification successful` (`logs/flash-bl-1.txt`).
5. Run `xds110reset -s <probe serial>`, then `BootCommander -s=xcp -t=xcp_rs232 -d=/dev/cu.usbmodem<probe serial>1 -b=115200 -t6=400 <scratch>/app_v1.srec`. The port prints `OBLT-APP v1 t=<s> ...` once a second. The full proof (`host/proof.py`: both versions, two interrupted downloads, timed full downloads, three resets) is `OUTDIR=<scratch> bash run_proof.sh <probe serial> <python with pyserial> <folder>/BootCommander`; it ends three times in `RESULT PASS (10 checks, 0 fails)`. Every reset in it is the reset line, because the board FAQ records a software reset over the debug link leaving the core stopped in a fault (cause suspected there).
6. `bash restore.sh <backup folder> <probe serial>` writes `main-flash.bin` back and prints `MATCH` (`logs/restore.txt`).

## Limits and what this does not show

- Integrity, not authenticity: the checksum marks a complete write. OpenBLT's seed-and-key password step and AES module were not enabled.
- One bank: no atomic switch. OpenBLT's sector table keeps the bootloader out of its erase range, but the flash controller does not, so a faulty application can still erase it.
- The interruption is a killed host process, not a cut cable or a power loss. A reset during a block write was not run here; [uart-update-mspm0](../uart-update-mspm0/README.md) ran 113 of them with its own bootloader.
- The backdoor wait is a build setting and sets the start-up time; a shorter wait leaves less time for a host to connect. The proof passes `-t6=400` (`host/proof.py`) for a longer connect; the default was not run against the board.
- Only 115,200 baud was run. The Mac build of BootCommander uses a stub for the SocketCAN interface and `-D__time_t=time_t` (`host/build_host.sh`); no upstream file is edited. Images are made with `tiarmobjcopy -O srec` (`build.sh`).
- Not done: CAN, USB, a command in the demo application that starts the bootloader (a new download needs a reset), write protection of the bootloader sectors, any use of the BSL or BCR.
- OpenBLT's shipped STM32G071 demo bootloader is 7.4 kB in a 10 kB linker region (`Target/Demo/ARMCM0_STM32G0_Nucleo_G071RB_GCC/Boot`); this one is 0.6 percent smaller, with a different compiler, options and code density. OpenBLT publishes no download times.
- One board, one probe, one baud rate, one host. The board's clock ran 0.116 percent slow against the Mac (330 console lines over 329.4 s, `logs/clockfit.txt`), so the 1,000 ms wait is about 1,001 ms of real time.

## FAQ

**BootCommander does not connect after a reset.** The bootloader listens only for the backdoor wait (1,000 ms here). Start BootCommander right after the reset and pass `-t6=400`, as the proof does.

**Can the download run faster than 115,200 baud?** Not shown: only 115,200 baud was run.

## Source and license

OpenBLT is released under the GNU GPL version 3 or any later version, or under a commercial license from its authors (`third-party/openblt/Doc/license.html` and the header of each OpenBLT source file). The pinned copy is in `third-party/openblt/` (commit `cb5ec47`, no change to its files). In this folder, `flash.c`, `flash.h`, `nvm.c`, `rs232.c`, `types.h`, `cpu.c` and `timer.c` are derived from OpenBLT's `_template` target, and `flash_hw.c`, `flash_hw.h` and `blt_info.h` carry the same OpenBLT header; all sit under `Target/Source/ARMCM0_MSPM0`. The bootloader and `host/build_host.sh` build and link with OpenBLT's core and host sources. A product that ships this bootloader (OpenBLT's core plus this target) must offer its recipients the source of that bootloader, including this target and any change, under GPL version 3 or later, with installation information where GPL section 6 applies, unless you buy the commercial license. An application image that links no OpenBLT code is a separate program. This is a summary, not legal advice.

## Where these facts come from

Measured 2026-12-14 on one LP-MSPM0G5187 Rev. A (tools in `logs/versions.txt`). A search of the whole OpenBLT tree at commit `cb5ec47` for "mspm0", "msp432" and "ti_msp" finds 5 files, all TinyUSB library copies inside STM32 demo projects, and no OpenBLT target for MSPM0 (`logs/step0-no-mspm0.txt`). OpenBLT's USB transport (a vendor bulk pipe, `xcptpusb.c`) was not built or run.

Next: [uart-update-mspm0](../uart-update-mspm0/README.md) for a bootloader with a rollback.
