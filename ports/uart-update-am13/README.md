# UART firmware update with two slots and rollback on the LP-AM13E230

Terms: [vocab](../../docs/vocab.md). Board fixes: [FAQ](../../am13e230/FAQ.md).

## What you get

A bootloader of 8.3 kB and a Python host (pyserial only) that update the application over the LaunchPad kit's backchannel serial port (the probe's USB serial link). Two application slots of 128 kB, and a rollback: a new image runs once as a trial, and if it never confirms itself, the next reset runs the older image. The 11.4 kB test image updates in 0.53 s at 921,600 baud. The bootloader adds 52.1 ms to start-up on a confirmed boot with one image checked (56.9 ms on the first, trial boot with two images checked); 50 ms of it is the update window, a build setting. Everything is in main flash: no write to NONMAIN (the chip's boot-settings flash region), no button press, and no bank swap (using the chip's second flash bank as the boot bank). NONMAIN read back identical to its backup after the runs (`logs/restore.txt`).

| Proof | Result | Log |
|---|---|---|
| Three runs of five steps (update, refusal of a flipped bit, frame resent, rollback, resume) | 0 fails in each | `logs/run1.txt` to `run3.txt` |
| Reset through the probe during 28 update attempts | 22 resets landed and a bootable image followed each; in 6 tries the reset did not fire (cause not known, see FAQ) | `logs/reset-test.txt` |
| Update time | 0.530, 0.530, 0.528 s | `logs/measure1.txt` to `measure3.txt` |
| Bootloader size | 8.3 kB flash (limit 16 kB), 3.1 kB RAM | `logs/size.txt` |

Every measurement and the reset test line by line: [RESULTS.md](RESULTS.md).

## Layout

| Region | Address | Who writes it |
|---|---|---|
| Bootloader | 0x00000 to 0x03FFF | the debugger only |
| Confirm log (one 2 kB sector, 16-byte records) | 0x04000 | the confirmed application (it runs from bank 1) |
| Slot A | 0x40000, 128 kB | the bootloader (it runs from bank 0) |
| Slot B | 0x60000, 128 kB | the bootloader |

A slot starts with a 2 kB header sector, then the image at +0x800. A slot holds an image of up to 126 kB (`max_len` 129024 in `logs/run3.txt`). Without a bank swap, an image is linked for its slot; the host sends the file the bootloader's hello answer names. No bank swap was set up here.

Boot choice: of the slots whose header and image CRC check out, the highest confirmed version runs. A version that is not confirmed runs once as a trial; if it never confirms, the next reset runs the older image. If nothing is valid, the bootloader stays in update mode.

Update: after a reset the bootloader listens for 50 ms for a hello frame, or skips the wait when the application left a request in RAM (the test application does that on the console byte `U`, see `app/app_main.c`). The start frame erases the slot's header sector, so a cut leaves the slot invalid. Data blocks follow, up to 1 kB each with a CRC-32; a bad frame is answered with the offset wanted next. At the end frame the bootloader checks the image CRC, writes the header last and resets. A failed check leaves the old image running.

## Steps

You need TI Arm Clang, SysConfig, the AM13 SDK (folders in `build.sh`), DSLite (TI's command-line flash tool, from UniFlash), TI's OpenOCD (reset test) and pyserial. `host/uu.py` looks for a folder named `ti-openocd` inside a `ti` folder in your home folder; set `OPENOCD` to the OpenOCD folder if yours is elsewhere.

`<probe serial>` is the serial number of the LaunchPad kit's debug probe. With the board plugged in, run `ls /dev/cu.usbmodem*`: the device is `/dev/cu.usbmodem<probe serial>1`, so the serial is the digits between `usbmodem` and the final `1`. `<python with pyserial>` is the path of a Python 3 that has pyserial installed.

1. Build the images to `out/` and the sizes to `logs/size.txt`:

       bash build.sh

2. Write the bootloader once, in main flash only. The script ends with `Program verification successful` and then `Failed: Target is not halted` (`logs/flash-bl-1.txt`, `logs/flash-bl-2.txt`). The second line is expected; the flash is good (board FAQ).

       bash flash.sh out/bl.out <probe serial>

3. Send the first image. The host prints a line that starts `UPDATE OK slot=`.

       python3 host/uu.py --serial <probe serial> update --version 1 --image-a out/app_v1_A.bin --image-b out/app_v1_B.bin

4. Watch the console: you see `ALIVE` lines and a `CONFIRM` line 2 s after start.

       python3 host/uu.py --serial <probe serial> watch --seconds 5

5. Run the three proof runs, each ending in `RESULT PASS (0 fails)`, then the reset test, which ends in `RESULT PASS: 28 iterations, 0 fails`:

       bash run_proof.sh <probe serial> <python with pyserial>

To put your board back afterwards, save its flash before step 1 with `python3 tools/frl/frl.py backup --board am13e230 --probe <probe serial>` from the repo root, and keep the folder it prints. Then run `restore_dslite.sh <that folder> <probe serial>`; it compares main flash and NONMAIN with the backup, and both matched (`logs/restore.txt`).

Logged runs: 2026-12-14, TI Arm Clang 5.1.1.LTS and AM13E2x SDK 26.01.00.03, on a Mac. The versions of DSLite, SysConfig, OpenOCD and pyserial were not recorded.

## FAQ

**Each start and end frame takes 30 ms.** `logs/measure1.txt` shows 0.030 s for the start frame and for the end frame. Suspected cause: the probe's serial bridge; not confirmed.

**The reset did not fire in 6 of 28 tries.** `logs/reset-test.txt` shows `reset never fired after start frame` at tries 6, 11, 14, 15, 21 and 25. Each of those updates finished and the new image ran, so they do not test a cut. The cause is not known. If it happens in your run, count it as a completed update, not a passed cut, and rerun.

## Limits and what this does not show

- Integrity, not authenticity: the header carries a CRC-32 of the image, so a damaged image is refused, but anyone who can reach the port can send any image. There is no signature, no key and no encryption. Transport is the backchannel serial port only.
- No customer secure code (CSC, a first-stage program the ROM runs) and no secure boot: those need NONMAIN or OTP (one-time-programmable memory) writes, listed below.
- The resets were SYSRESETREQ (a software reset request) written over the two-wire SWD debug link with the debugger attached (`host/uu.py`), not a power cut. A power loss during a program was not tried. The number of landed resets (22) is small.
- One board, one probe, one image size (11.4 kB). A 100 kB image would take about 4 s (extrapolated from 40 us a byte, not measured).
- The confirm log is erased and restarted when it is full (128 records); not run.

## Not done: writes to NONMAIN or OTP

None of these was done.
- Bank swap: set `nonmain.flashBankSwap` and `nonmain.cscExists` in the boot settings (BCR, in NONMAIN; SysConfig, CCS option "program non-main flash"), then write the swap register from customer secure code. A wrong BCR leaves a board that needs recovery through the bootloader (BSL, the chip's built-in serial bootloader).
- Signed images: provision four AES-CMAC keys into OTP with `ti-cst provision-keys`. Irreversible.
- Update by the ROM BSL without buttons: BCR BSL invoke settings.

Next: run `bash run_proof.sh`, then read the limits.
