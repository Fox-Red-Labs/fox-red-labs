# ChibiOS RT, an MSPM0 HAL port and a USB CDC driver on the LP-MSPM0G5187

ChibiOS 21.11.5 (RT kernel 7.0.6) runs on the LP-MSPM0G5187's Cortex-M0+ at 80 MHz. Its own RT test suite passes 48 of 48 test cases in each of 3 resets, in a 34.3 kB image with 10.3 kB of RAM. A new MSPM0 HAL port (PAL pin driver, interrupt SERIAL, and a USB device driver for the chip's MUSB core) passes 36 of 36 pin checks and echoes 5.25 kB, and the USB serial port echoes 5 blocks of 64 kB with matching CRC-32 at 547 to 554 kB/s each way in each of 3 runs. Flash-backed EEPROM emulation keeps 126 words through 120 resets sent while the board was writing, with 0 wrong words and 0 hangs. **Status: partial.** Stage 1 (kernel and HAL port) and stage 2 (USB serial) are done; stage 3 (QMK) was not reached.

> Disclosure: Fox Red Labs is a lab run by a TI employee on personal time. Contributors' projects are their own. Not affiliated with, sponsored by, or endorsed by Texas Instruments or any other manufacturer.

Terms: [vocab](../../docs/vocab.md), [LP-MSPM0G5187 FAQ](../../mspm0g5187/FAQ.md). **ChibiOS** is a small real-time OS (RT its kernel, HAL its driver layer), **PAL** its pin driver, **SERIAL** its UART driver. **MUSB** is the chip's USB core, **CDC** the USB serial class, **HID** the keyboard class. **ARMv6-M** is the Cortex-M0+ instruction set, **IOMUX** the pin multiplexer, **DSLite** UniFlash's command-line flasher. 1 kB = 1,024 bytes. Checked 2026-12-14 on a Mac with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, UniFlash 9.6.0, xPack OpenOCD 0.12.0-7 and XDS110 probe firmware 3.0.0.43 (`logs/tool-versions.txt`).

## What ran

| Stage | Result | Flash, RAM |
|---|---|---|
| 1, RT suite, polled console | 48 of 48 cases SUCCESS in each of 3 resets (`logs/rt1.txt` to `rt3.txt`) | 34.3 kB, 10.3 kB |
| 1, HAL port | PAL 36 of 36, SERIAL echo 5.25 kB with 0 line-error flags, suite over SERIAL 48 of 48, in each of 3 runs (`logs/hal1.txt` to `hal3.txt`, `hal-suite1.txt` to `3`) | 36.2 kB, 10.3 kB |
| 2, USB CDC | 5 of 5 blocks of 64 kB match in each of 3 runs; run medians 549.3, 554.4, 546.6 kB/s each way; the Mac lists it 0.5 to 0.9 s after a flash or reset (`logs/usb-proof-run1.txt` to `run3.txt`) | 15.6 kB, 10.1 kB |
| 3 step, HID typing (not QMK) | the board types `FOXRED-G5187-QMK-TEST`; 3 of 3 strings read back in each of 3 runs, 131 reports, 0 malformed (`logs/hid-run1.txt` to `run3.txt`) | 13.9 kB, 8.8 kB |
| 3 step, flash EEPROM | 126 words kept; 3 runs of 40 resets sent during writes, 120 of 120 boots read back 0 wrong words, 0 hangs; 77 boots were cut mid-pass (`logs/eeprom-cut-run1.txt` to `run3.txt`) | 12.1 kB, 8.6 kB |
| Kernel clock | 0.53 percent fast against the Mac, line fit of 33 lines over 318 s (`logs/rt-clock.txt`) | |

Sizes: `logs/size.txt`, `logs/size-eeprom.txt`. Speed, the USB fit, the CherryUSB comparison and the design are in [RESULTS.md](RESULTS.md).

## Source and license

ChibiOS 21.11.5 (commit f4bbadf964fc) sits unedited in `third-party/chibios/`. Its `license.txt` is the GNU GPL version 3. Its kernel files (for example `os/rt/src/chsys.c`) and `os/test/src/ch_test.c` carry a GPL version 3 header; its HAL core (`os/hal/src/*.c`), `osal.c`, `chprintf.c` and `nvic.c` carry Apache-2.0 headers. `os/license/chlicense.h` also lists a "GPL3 + Exception" setting; its text is not in the tree. This port's files (`chibios-port/`, `board/`) mostly carry an Apache-2.0 header in the style of the ChibiOS demos, and `hal_usb_lld.c` follows the register sequences of CherryUSB's MUSB driver (Apache-2.0, `third-party/cherryusb/LICENSE`, commit 41894d3, not compiled here). A product that ships this code distributes code under those licenses, and its maker reads their terms.

## What broke

The MSPM0 SDK has no ChibiOS example and ChibiOS has no MSPM0 port. The ARMv6-M kernel port is used as it is; the HAL port and MUSB driver are new.

- **Build stop on the time module.** ChibiOS's `chtm.h` line 52 refuses `CH_CFG_USE_TM` without `PORT_SUPPORTS_RT`, and the Cortex-M0+ has no cycle counter, so `CH_CFG_USE_TM` is FALSE in `board/chconf.h`. The suite's time-measurement cases are compiled out; 48 cases run, the same count as the AM13 port.
- **Irregular pad numbers.** The IOMUX register of a pad does not follow a formula (PA10 is PINCM21), so PAL reads a table made by `host/gen_pincm.py` from the SDK header.
- **USB status stage.** The core finishes the status stage by itself once DATAEND is set, so the driver reports it from the interrupt instead of waiting for a packet (`hal_usb_lld.c`, `e0_status_out_pending`).
- **EEPROM, lost words.** Two program commands back to back lost every second word: a page showed erased words between valid records (`logs/eeprom-flash-probe-before.txt`). Waiting for the flash controller after each command put all 12 of 12 words in place (`logs/eeprom-flash-probe.txt`).
- **EEPROM, silent image.** The first image printed nothing after a reset and its core sat in `NMI_Handler` (`logs/torn-write-nmi.txt`). The cause is not proven. The later image waits for the controller, starts 1 s late and builds with `CORTEX_ALTERNATE_SWITCH=TRUE`; no log shows which of these removed the hang.

Board FAQ entries, with cause tags, are in `BOARD-DOC-LINES.md`.

## Limits

- One compiler (`-O2`), one clock (80 MHz), periodic tick.
- SERIAL ran at 115,200 baud on UC0 only, without provoking line errors. PAL ran on one pad (PA24, the LED) and a one-bit group.
- USB: device mode, full speed, one Mac. No hub, suspend, unplug, isochronous or DMA test.
- EEPROM: no reset left a torn word, so the code that skips one has not run on a real one. Words forced to a wrong ECC byte read back cleanly (`logs/eeprom-inject-run2.txt`), so no unreadable flash word has been made.
- QMK was not built: it needs a platform binding for the MSPM0, a 2-key keyboard folder and its own build tools.

## What this does not show

A product build, a long soak, EEPROM page wear or low-power use. The speed ratios cross cores and compilers; their causes were not isolated.

## Not done

Stage 3, a 2-key QMK keyboard on this port. It needs a jumper wire from one free header pin on J3 or J4 to GND for the second key of the 2-key matrix (the LaunchPad has one user switch, PA7).

## Restore

The board's main flash (sha256 `f4bee8e0ca766c34`) and NONMAIN (`a91fa8ec58e06de8`) were saved before the first flash (`logs/backup.txt`), then main flash was written back and both read back equal (`logs/restore.txt`, `logs/eeprom-restore.txt`). NONMAIN was never written. Save your own board's flash with DSLite or OpenOCD before you flash.

## Run it

You need `third-party/chibios`, the TI tools above, Python 3 with pyserial (`pip install pyserial`), libhidapi for the HID check (`brew install hidapi`) and an LP-MSPM0G5187. `<probe serial>` is the XDS110 serial from `system_profiler SPUSBDataType`:

    cd ports/chibios-mspm0
    bash build.sh rt

Prints text 35136, bss 10504.

    bash flash.sh out/rt/chibios.out <probe serial>
    python3 host/capture.py --port /dev/cu.usbmodem<probe serial>1 --probe <probe serial>

It ends with `Final result: SUCCESS`.

    bash build.sh usb && bash host/run3.sh out/usb/chibios.out <probe serial> usb-proof

Each log ends with `RESULT: PASS`.

    bash build.sh hid && bash flash.sh out/hid/chibios.out <probe serial> && python3 host/hid_check.py --reset --probe <probe serial>

Prints `strings_matched=3 of 3` and `RESULT: PASS`.
