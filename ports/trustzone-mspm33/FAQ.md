# TrustZone on the LP-MSPM33C321A: questions

### Does the secure image need its own HardFault handler?

It defines one, an endless loop that keeps the state for a debugger (`src/secure_main.c` line 76).

### A non-secure read of secure memory hangs the secure image in an endless loop instead of reporting. Why?

The SecureFault was not enabled. Set `SCB->SHCSR |= SCB_SHCSR_SECUREFAULTENA_Msk` in the secure image, as `src/secure_main.c` line 132 does.

### The serial port prints `SECURE FAULT refused: halt` and then nothing. Is it broken?

No, that is the handler refusing a fault that is not a plain data-access violation (for example a branch from non-secure code to a secure address that is not a gateway), or one whose stacked PC is not non-secure memory. It stops on purpose. Reset the board: `xds110reset -s <probe serial> -a toggle -d 200`. Last line of `logs/run1.log`.

### Does a direct read of the key give a BusFault or a SecureFault?

A SecureFault, with SFSR 0x48 (AUVIOL and SFARVALID) and SFAR equal to the address, for secure flash, secure SRAM and the non-secure alias of secure flash. The SAU and the fixed address split call all three secure, so the GSC is not reached. `logs/run1.log` CHK 09 to 11. A BusFault or secure NMI from the GSC needs an address the SAU calls non-secure; not tested.

### `tools/preflight_image.py` refuses an image. Do I flash it?

No. Do not flash past a refusal. If the image is a non-secure one (flash from 0x00010000, SRAM from 0x20010000), update the repository: the checker has known these addresses since 2026-12-13 and passes both images of this port. If it still refuses, the image is outside the chip's memory or the board's memory record is missing a region; fix that, then run the check again. The first non-secure image here was flashed past a refusal before the checker was fixed.

### Generated SysConfig macros for a one-pin GPIO group do not compile. Which names?

SysConfig names a one-pin group's macros `LED_GRP_PORT` and `LED_GRP_<pin>_PIN`, not `<group>_<pin>_PORT` (`src/ns_main.c` line 109 uses them).

### Can a debugger read the key?

Yes at the default debug level (L0): the debugger sees secure memory (SDK Security User Guide, debug levels). Moving to L1 or L2 means writing the boot configuration, which this port does not do.

### Which Python runs `host/run.py`?

One with pyserial. On the Mac used, `/usr/bin/python3` had it and the first `python3` on the path did not.
