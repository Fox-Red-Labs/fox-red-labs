# uart-update-am13: measurements and vendor survey

1 kB = 1,024 bytes. Board: LP-AM13E230, AM13E2x SDK 26.01.00.03, TI Arm Clang 5.1.1.LTS, run on 2026-12-14.

## Measurements

| What | Value | Log |
|---|---|---|
| Bootloader flash | 8,464 bytes (limit 16,384) | `logs/size.txt` |
| Bootloader RAM | 3,217 bytes, with a 2,048-byte stack | `logs/size.txt` |
| Test application | 11,632 bytes flash, 5,066 bytes RAM with a 4 kB stack | `logs/size.txt` |
| Update of the 11,632-byte image | 0.530, 0.530, 0.528 s with 1,024-byte blocks (about 21,950 bytes a second) | `logs/measure1.txt` to `measure3.txt` |
| Start frame and end frame | 0.030 s each | `logs/measure1.txt` |
| Data blocks | 0.470 s for 11,632 bytes (about 40 us a byte) | `logs/measure1.txt` |
| SDK flash driver | 7 sector erases at 2,867 to 2,868 us (20.07 ms); 727 programs of 16 bytes at 72 us (52.07 ms) | `logs/measure1.txt` to `measure3.txt` |
| Bootloader start-up, confirmed boot, one image checked | 52,136 us (50,001 us update window, 2,093 us CRC-32 check) | `logs/reset-test.txt` |
| Bootloader start-up, trial boot, two images checked | 56,940 us (4,187 us check) | `logs/reset-test-first-check.txt` |
| Bootloader start-up, check of one image, confirmed boot | 52,136 us (2,093 us check) | `logs/reset-test.txt`, last two lines |
| CRC-32 check cost | about 0.18 us a byte | `logs/reset-test.txt` (2,093 us for 11,632 bytes) |

## Reset test, line by line

`logs/reset-test.txt`: 28 iterations, 14 aimed at a random time up to 0.75 s after the start frame, 4 at the start frame, 10 at the end frame.

| Outcome | Count | Iterations |
|---|---|---|
| Reset landed, old image kept | 12 | 5, 9, 10, 12, 16, 17, 18, 19, 24, 26, 27, 28 |
| Reset landed, new image running | 10 | 1, 2, 3, 4, 7, 8, 13, 20, 22, 23 |
| Reset did not fire (log says `reset never fired after start frame`) | 6 | 6, 11, 14, 15, 21, 25 |

Of the 10 new-image cases, 3 (1, 22, 23) cut the new image's confirm window; each passed on the complete image's trial banner and a valid image after the next plain reset. The first check (`logs/reset-test-first-check.txt`) flagged 4 iterations (3, 4, 13, 23) with `unexpected banner`.

## What the SDK ships

The AM13E2x SDK 26.01.00.03 documents four related pieces. Read in the SDK documentation, not run here.

| Piece | What it is | What it needs |
|---|---|---|
| ROM bootloader (`ti-bsl`, UART or I2C) | info, read, range-erase, flash-firmware, change baud rate, factory reset, start application | The bootloader must be invoked (the S5 and S1 buttons, or a BCR setting). No rollback, no second slot |
| Flash bank swap | Upper bank used as logical bank 0 (`SYSCTL FLBANKSWP`, key 0x58) | BCR flags `flashBankSwap` and `cscExists` in NONMAIN; the write only works from customer secure code before INITDONE |
| Customer secure code (CSC) | A first-stage program the ROM runs before the main application | BCR flag `cscExists` in NONMAIN (the SDK example needs the CCS option "program non-main flash") |
| Secure boot (`ti-cst`) | AES-CMAC signed images | Four keys burned into OTP: irreversible |

The SDK flash example (`examples/driverlib/flash`) runs from bank 0, erases and programs bank 1 only, and warns never to write the bank the code runs from. This port follows that rule.
