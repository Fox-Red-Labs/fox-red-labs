# Class B style self tests in 2.4 kB of flash and 0.4 kB of RAM on the LP-MSPM0C1104

Works, and it is not a certified library: "Class B style" means the style of start-up checks that IEC 60730, the household-appliance safety standard, asks for. It makes no certification claim and no certification body has looked at it. Six start-up checks (CPU registers, a transparent March C- on live RAM, a CRC-16 over all main flash, a flipped-bit check, the clock against the 32 kHz oscillator, a stack guard) plus a control flow counter pass in 3 of 3 runs on the LP-MSPM0C1104 development kit, and a flipped flash bit makes the flash check fail. The image is 2.4 kB of flash and 0.4 kB of the chip's 1 kB of RAM (`logs/size.txt`), 192 bytes of that stack (the `STACK` default in `build.sh`).

```text
run1: verified=True done=0xC1A55B01 passes=6 flow=ok crc computed 1EDC stored 1EDC mclk 23998464 Hz
run2: verified=True done=0xC1A55B01 passes=6 flow=ok crc computed 1EDC stored 1EDC mclk 23996416 Hz
run3: verified=True done=0xC1A55B01 passes=6 flow=ok crc computed 1EDC stored 1EDC mclk 23998464 Hz
flipped: done=0xC1A55B00 passes=5 crc computed 3CD8 stored 1EDC   (S3 flash.crc16 FAIL, as it must)
```

Tested 2026-12-14 on a Mac (macOS 26.5.1) with MSPM0 SDK 2.11.00.07, SysConfig 1.28.0, TI Arm Clang 5.1.1.LTS, xPack OpenOCD 0.12.0 and probe firmware 3.0.0.43 (`logs/tool-versions.txt`). Every number is in [RESULTS.md](RESULTS.md).

Terms: [vocab](../../docs/vocab.md). **March C-** writes and reads every RAM word up and down in six passes. **Transparent** means a chunk is saved, tested and put back, so live data survives. **FCC** is the chip's frequency clock counter. **SYSOSC** is the chip's 24 MHz internal oscillator. **SWD** is the debug wire. **WFI** puts the core to sleep until an event. **ppm** is parts per million (10,000 ppm is 1 percent). 1 kB = 1,024 bytes. Board notes: [LP-MSPM0C1104 FAQ](../../mspm0c1104/FAQ.md). The test code is [portability/classb-selftest](../../portability/classb-selftest/README.md), built here without the ST layer and without a UART.

## What it checks

| # | Test | What passes |
|---|---|---|
| S1 | CPU registers | r0 to r12 with two patterns, the flags, PRIMASK, MSP and LR |
| S2 | March C-, transparent | 24 live words in 3 chunks of 8, content equal afterwards |
| S3 | Flash CRC-16 | hardware CRC (polynomial 0x1021, seed 0xFFFF) over bytes 0 to 0x3FFD equals the halfword in the last two bytes of flash |
| S4 | CRC sees a flipped bit | a 16-byte RAM copy of the vectors gives a different CRC with one bit changed |
| S5 | Clock | SYSOSC counted by the FCC over 32 periods of the 32 kHz oscillator is within 5 percent of 24 MHz, and a reading 20 percent high is judged a failure |
| S6 | Stack guard | an untouched pattern reads intact; one changed word reads damaged |

`patch_crc.py` writes the CRC reference into the image after the link and pads the file to 16 kB with 0xFF. It matches the hardware CRC (TI's example vector, 0x5B56). The chip has CRC-16 only, so the larger boards' 32-bit CRC is not used. The 5 percent clock limit is too tight for a worst-case chip: see the clock section.

The flipped-bit check flips a bit in the unused 0xFF padding at offset 0x1000, not in code, because a flash CRC test cannot report a fault in the code that runs it.

## The clock test measures a ratio, not a frequency

The FCC count was 23,436, 23,434 and 23,436 for 32 reference periods. One count is 1,024 Hz, 0.004 percent. The counter divides SYSOSC by the 32 kHz oscillator, so the 23,998,464 Hz in the block above is right only if that oscillator is exactly 32,768 Hz. It is not: the Mac timed SYSOSC over 3 runs of 90 s and got 24,138,971 to 24,139,824 Hz, 0.58 percent fast, while the counter says 24.00 MHz. The counter ratio is 732.31 to 732.35 SYSOSC cycles per 32 kHz cycle against 732.42 nominal, so the 32 kHz oscillator is at about 32,962 Hz, 0.59 percent fast. Both oscillators drifting the same way hides in the ratio. Method and per-run table: RESULTS.md (`logs/clock-summary.txt`).

An earlier clock-check image read a ratio of 732.14 to 732.17 (`data/results/mspm0c1104.csv`, test `fcc_sysosc_per_lfclk`, variant `clockcheck`), 0.1 to 0.2 count below these runs. The cause was not found; suspected cause: a different image and run (not rerun).

Data sheet SLASF90E (public PDF, sections 7.9.1 and 7.9.2) gives SYSOSC at 24 MHz without the correction loop within -2.5 to +2.5 percent over -40 to 125 C, and the 32 kHz oscillator within -3 to +3 percent up to 85 C and -5 to +5 percent up to 125 C.

What the clock test can and cannot see on this chip:

- It sees a stopped or grossly wrong clock: a 20 percent error is judged a failure.
- It cannot see a SYSOSC error that sits inside the pass limit plus the reference's own error. A SYSOSC error s hides when (1 + s) / (1 + r) stays within 5 percent, with r the 32 kHz oscillator's error. At r = +3 percent that is s up to +8.2 percent (1.05 x 1.03 = 1.0815); at r = -3 percent, s down to -7.9 percent (0.95 x 0.97 = 0.9215). With the 125 C figure r = +-5 percent, about +10.3 and -9.8 percent. The blind zone is about 8 percent to 85 C and about 10 percent to 125 C, not 3 percent.
- It cannot see both oscillators shifting the same way, as here.
- A 5 percent limit can fail a good chip. The worst data sheet case is SYSOSC at -2.5 percent with the 32 kHz oscillator at +3 percent: 5.5 percent apart as a plain difference (-2.5 against +5 is 7.5 percent to 125 C). Use a limit of 6 percent or more up to 85 C and 8 percent or more up to 125 C, or calibrate the expected count on the unit. Read a pass as "the main clock is near 24 MHz", not as an accuracy.

## Build and run

This programs the board's main flash and replaces what is on it. `run.sh` backs the flash up first and prints the restore command; keep that folder.

1. Set `MSPM0_SDK_INSTALL_DIR` (MSPM0 SDK 2.11.00.07) and `TICLANG_ARMCOMPILER` (TI Arm Clang 5.1.1.LTS).
2. `ports/classb-c1104/build.sh` uses SysConfig and leaves `out/classb_c1104.bin`.
3. `PROBE=<probe serial> OCD=<xPack OpenOCD folder> ports/classb-c1104/run.sh` programs 3 clean runs and the flipped-bit image, then reads the result block over SWD (no UART, so no wires and no shunts).
4. The last line reads `RESULT: 3 clean runs PASS | flipped bit caught PASS`.

The board was backed up before the runs and restored after them, both compared by read-back hash (`logs/backup-raw.txt`, `logs/restore-raw.txt`). The pre-flash check said SAFE (`logs/preflight.txt`). Programming the 16 kB image with verify took 6.33 and 6.39 s in runs 2 and 3; run 1 took 19.13 s, suspected cause a busy Mac (not rerun). Per-test run times were not measured.

The image ends in a `WFI` loop, so the debug port stays up, and never touches PA19, PA20 or PA1. The code lights PA22 when everything passes; the LED was not watched, so read the result block.

## What this does not show

The watchdog reset test of the larger boards' version is left out: it resets the chip on purpose, and this chip's FAQ lists reset loops as the way it locks up. Run-time use (the tests called from a live program) was not tried; S2 is written for it.

Next: add the watchdog reset test on a board that can recover, or call S2 from a live program.

## Source and license

The test files are from `portability/classb-selftest/src`, used unchanged. `board/main.c`, `board/clockcheck_main.c`, the SysConfig files, `patch_crc.py`, `host/` and the shell scripts are written by the lab and carry no license line of their own; the repository's code license, BSD-3-Clause, applies (root README, "License"). The MSPM0 SDK DriverLib is TI's and keeps TI's license. No `third-party/` folder is used.
