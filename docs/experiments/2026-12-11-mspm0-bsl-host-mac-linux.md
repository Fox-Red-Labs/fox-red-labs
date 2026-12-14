<!-- experiment
id: E366
board: LP-MSPM0G3519
date: 2026-12-11
status: works
reached: verified
line: Works on the LP-MSPM0G3519 from macOS: a one-file Python host flashed a 4.4 kB program through the ROM serial bootloader in 3 of 3 runs (6.7 and 8.4 s at 9,600 baud, 3.0 s at 115,200), the chip's CRC equal to the image's each time and the new program answering afterwards. The LP-MSPM0G3507 followed on 2026-12-12, 3 of 3, after the host learned to ask a wrong first CRC answer again, then the LP-MSPM0L2228 and LP-MSPM0G5187, 3 of 3 each with the host unchanged. Should work, not yet shown: Linux, other MSPM0G and MSPM0L parts, entry by the invoke pin.
stop: none
page: none
-->
# A serial bootloader host for MSPM0 on macOS and Linux, proven on the LP-MSPM0G3519

Works on the LP-MSPM0G3519 from macOS. `tools/bsl/mspm0_bsl.py` is one Python file with no dependencies. It connected to the chip's ROM bootloader over the kit's USB serial port, unlocked it, erased five sectors, programmed a 4.4 kB image, checked it by CRC and started the program, in 3 of 3 runs. How to use it: [the guide](../guides/mspm0-bsl-mac-linux.md).

The LP-MSPM0G3507 followed on 2026-12-12: 3 of 3 runs (7.61 and 7.33 s at 9,600 baud, 2.14 s at 115,200, a 4.9 kB image), after one change to the host, described under "What broke".

The LP-MSPM0L2228 and LP-MSPM0G5187 followed the same evening with no change to the host: 3 of 3 runs each, the first CRC answer right every time. LP-MSPM0L2228: 7.76 and 8.51 s at 9,600 baud, 2.21 s at 115,200, a 5.8 kB image. LP-MSPM0G5187: 8.09 and 7.75 s, 2.15 s, a 5.3 kB image. Both read PA10 and PA11 from their boot configuration, the pins of the kit's own USB serial port, so no wire was added.

| Run | Rate | Whole command | Program phase | Device CRC | Image CRC | New program echoed |
|---|---|---|---|---|---|---|
| 1 | 9,600 baud | 8.4 s | 5.3 s | 0xA02E155D | 0xA02E155D | yes |
| 2 | 9,600 baud | 6.7 s | 5.2 s | 0xA02E155D | 0xA02E155D | yes |
| 3 | 115,200 baud | 3.0 s | 0.5 s | 0xA02E155D | 0xA02E155D | yes |

Terms: [docs/vocab.md](../vocab.md). The **BSL** is the bootloader in the chip's ROM; it takes commands over UART. 1 KB = 1,024 bytes.

## Question

The bootloader host programs in MSPM0 SDK 2.11.00.07 (`tools/bsl`) ship as Windows executables, with Python source for the graphical one. Can a small host written from the public protocol document (MSPM0 Bootloader User's Guide, SLAU887) do the whole job from a Mac or a Linux machine?

## Expectation, written first

`tools/bsl/logs/mspm0g3519/EXPECTATION-2026-12-11.txt`: a 32 kB buffer, an erase of 0x0000 to 0x13FF only, one CRC range of 5 kB that matches, 6 to 9 s at 9,600 baud and 1 to 2 s at 115,200, and an echo from the new program. Measured: as expected, except that the whole command at 115,200 baud took 3.0 s. The transfer took 0.5 s; everything around it took 1.5 to 3.1 s: opening the port (0.01 to 2.2 s), a first connection packet that went unanswered for a second, the unlock, the erase and the CRC check. The whole-command time is `command_seconds` in the last line of each log, written by the tool.

## Method

- Board: one LP-MSPM0G3519, jumpers J12 and J13 on the XDS side so PA10 and PA11 reach the kit's USB serial port. Host: a Mac with Apple Silicon, Python 3.14.
- Backup first: all 512 KB of main flash read twice with the probe and found equal; put back afterwards and read back equal (sha256 `397adc5ff27cb44d`). The boot configuration (NONMAIN) was read before and after and did not change. The backup, the three runs and the restore are in `tools/bsl/logs/mspm0g3519/series-backup-flash-restore.txt`.
- LP-MSPM0G3507 (2026-12-12): the same method with `tools/bsl/bench/g3507_cycle.sh`; backup, three runs and restore are in `tools/bsl/logs/mspm0g3507/series-backup-flash-restore.txt`, and main flash read back equal before and after.
- LP-MSPM0L2228 and LP-MSPM0G5187 (2026-12-12): the same method with `tools/bsl/bench/mspm0l2228_cycle.sh` and `mspm0g5187_cycle.sh`. Before the first run, the bootloader pins were read from each chip's boot configuration (read only) and an expectation was written (`tools/bsl/logs/<part>/EXPECTATION-2026-12-12.txt`). It expected 6 to 8 sectors erased, 6 to 9 s at 9,600 baud, 2 to 3 s at 115,200 and 15 of 15 echo bytes. All of it held. The runs erased 6 sectors and took 7.75 to 8.51 s at 9,600 baud and 2.15 and 2.21 s at 115,200, with 15 of 15 bytes echoed. Each board's previous program was put back and read back equal to its backup; the boot configuration was never written (`series-backup-flash-restore.txt` in each folder).
- Entry to the bootloader: a small program written with the probe calls `fr_jump_to_bsl()` (a reset at the bootloader-entry level) two seconds after it starts. The invoke pin was not used. The lab's helper function does not cover the LP-MSPM0L2228 and LP-MSPM0G5187 yet, so on those two the same sequence (clear SRAM, then the bootloader-entry reset) is in `tools/bsl/bench/app_bsl_jump.c`; the SDK has no software-invoke example for the G5187, and it worked there unchanged.
- Each run is `tools/bsl/bench/g3519_cycle.sh`: `mspm0_bsl.py --port <port> --log <file> flash uart_echo.out`, run 3 with `--baud 115200`, then `check_log.py`, then `bench/echo_check.py`. The image is a 9,600-baud echo program, different from the one that was running.
- Pass rule: `tools/bsl/check_log.py` passes the log (connection, device information, unlock, erase, program, device CRC equal to image CRC, start, every logged packet's CRC recomputed), and the chip then echoes a 15-byte line at 9,600 baud, which only the new program does (`<run>-echo.json` holds the bytes sent and received).

## What broke, and the fix

- **One connection packet is not enough.** The first attempt sent a single connection packet one second after the reset and got no answer. In a later series of three, one run stopped at once: a stray 0x55 byte, left on the line by the program that ran before the reset, arrived 4 ms after the packet was sent and was read as a refusal. The host now repeats the connection packet about once a second for 8 seconds, through silence and through a refusal. In the three runs above, the second packet was the one accepted each time. A bootloader that has gone to sleep also needs one packet to wake before it answers the next.
- **A probe's soft reset does not leave the bootloader.** After the program asked for the bootloader, the chip stayed there: the probe could write new images, and each read back correctly, but none started after OpenOCD's `reset run`. The bootloader's start application command started the program at once. If a board flashes and verifies but prints nothing, send `mspm0_bsl.py --port <port> start`, or pulse NRST.
- **The LP-MSPM0G3507's ROM answered its first CRC command wrongly.** On every entry (two attempts that stopped at it, then the three runs) the first CRC answer after entering the bootloader was 0x20264297 for the 5.0 kB at address 0, where the image's is 0x1EBD5DBA. Asked again in the same session it gave the right value, and a probe read the flash back correct. The host now asks once more after a mismatch and fails only if the second answer differs too; the log line is `verify_first_answer_wrong`. The cause is not known. Runs: `tools/bsl/logs/mspm0g3507/series-backup-flash-restore.txt`.
- **On macOS use the `cu.` port name.** The runs that worked used `/dev/cu.usbmodem<serial>1`.

## Checked without a board

`tools/tests/test_mspm0_bsl.py`, 43 tests: the host builds each of the 11 example packets printed in SLAU887 byte for byte, parses the guide's example responses and two responses a real chip sent, and runs the whole flow against a simulated bootloader, including a flipped bit (verification fails, the program is not started), a wrong password (nothing is erased), a stray byte before the connection (retried), a short range with `--no-erase` (read back and compared, never passed unchecked) and NONMAIN data in the image (skipped, never written).

## Not shown

Linux. Any part but the MSPM0G3519, MSPM0G3507, MSPM0L2228 and MSPM0G5187. Entry by the invoke pin or on a blank chip (on the LP-MSPM0G3507 only the no-button case was checked: no answer, as expected). A USB serial adapter in place of the kit's port. A password other than the default. Mass erase. Images above 5.8 kB. The I2C interface.
