# Class B style self tests for MSPM0G5187 and MSPM0L2228, with the names an ST user expects

**What you get.** Ten self tests, S1 to S10, that passed on an LP-MSPM0G5187 and an LP-MSPM0L2228 in 3 of 3 runs each, 10 of 10 rows every run (`logs/g5187-run1.log` to `run3`, `logs/l2228-run1.log` to `run3`). The tests are CPU registers, a March RAM test, a flash CRC-32, a clock check and a watchdog reset test. A start-up subset (S2, S3, S5, S7) costs about 18.9 ms at 32 MHz on both boards.

Run 1 is the first boot of a freshly written image: the watchdog test arms the watchdog (WWDT0, the chip's window watchdog), the chip resets itself 37 ms later on the G5187 and 36 ms later on the L2228, and the second boot reads reset cause 14 (WWDT0 violation). Runs 2 and 3 pulse the board's NRST reset pin with no new image written; S5 then compares the flash CRC-32 with the value saved in run 1.

| | LP-MSPM0G5187 | LP-MSPM0L2228 |
|---|---|---|
| Rows passing, runs 1 / 2 / 3 | 10 / 10 / 10, 0 FAIL | 10 / 10 / 10, 0 FAIL |
| Image flash, RAM | 12.7 kB, 2.5 kB (`logs/size-run-g5187.txt`) | 12.8 kB, 2.5 kB (`logs/size-run-l2228.txt`) |
| Reset cause on the second boot (S1) | 14 | 14 |
| Clock in S7, runs 1 / 2 / 3 (expected 32,000,000 Hz) | 31,929,344 / 31,933,440 / 31,947,776 Hz | 32,304,128 / 32,302,080 / 32,300,032 Hz |
| CPU registers, S2 | 11 us | 11 us |
| March C- on 256 words (1 kB), S3 | 452 us | 493 us |
| Transparent March, 4 chunks of 16 words, S4 | 159 us | 175 us |
| CRC-32 over 8 kB of flash, S5 | 17.2 to 17.4 ms | 17.3 ms |
| Clock test, S7 | 1.07 to 1.10 ms | 1.10 ms |

Times are SysTick cycle counts around each call at 32 MHz (SysTick is the Arm core's built-in timer), printed on the `TIME` and `TIMEraw` lines after `STL done` (`TIMEraw` has the cycles). The clock reading is the ratio of MCLK (the main clock) to the internal 32 kHz oscillator (LFCLK) over 32 periods, so it is only as exact as that oscillator; the pass limit is 10 percent. All rows and times as results rows: `RESULTS-ROWS-2026-12-14.csv`.

Terms: [vocab](../../docs/vocab.md). **March C-** writes and reads every word up and down in six passes and finds stuck cells, transitions and coupling. **Transparent** means the test saves a chunk, tests it and puts it back, so it can run while the program lives. **Reset cause** is the chip's register that says why it last reset. **Slot** is the 1 kB flash sector that holds the learned CRC.

## What this is, and what TI ships

It is not a certified library, carries no certification claim, and does not replace a certification body's review. The tests follow the style of an appliance start-up and run-time check as in Class B of IEC 60730 (the household-appliance safety standard), and this page does not map them to its Annex H items. ST's X-CUBE-CLASSB function names are available for a design that already calls them (NAME-MAP.md, wrappers in `src/stl_st_names.h`).

TI lists an MSPM0 Diagnostic Library "for up to IEC60730 Class-B applications". The installed SDK 2.11.00.07 holds only its overview page; the library is released on request through the MSPM0-DIAGNOSTIC-LIB tool page (`logs/sdk-diagnostic-search.txt`). Its test list was therefore not read and no side-by-side is made here.

## Host proof

25 of 25 checks passed in each of 3 runs (`logs/host-run1.log`, `run2`, `run3`). On a 64-word model memory the March C- found every injected fault: 2,048 of 2,048 stuck-at-0, 2,048 of 2,048 stuck-at-1, 2,048 of 2,048 each of cannot-rise and cannot-fall, 4,032 of 4,032 address aliases and 8,064 of 8,064 coupling cases. The CRC equals an independent Python table-driven reference (`host/crc_ref.py`, `logs/crc-reference.txt`) on 4 vectors, and each of 8,192 single-bit flips in 1 kB changes it.

## Steps

Checked 2026-12-14 on a Mac (model and macOS version not recorded in the logs) with MSPM0 SDK 2.11.00.07 and DSLite 21.0.0.4106. You need an LP-MSPM0G5187 or LP-MSPM0L2228, the SDK, a TI Arm Clang compiler, OpenOCD with the XDS110 probe config, DSLite and the board's probe serial. The write replaces the program on the board.

1. Build. The output is `out/stl_<board>/stl_<board>.out`.

   ```text
   BOARD=mspm0g5187 bash build_mspm0.sh
   L2228_SYSCFG=portability/shim/stm32hal_on_mspm0/boards/mspm0l2228/selftest.syscfg BOARD=mspm0l2228 bash build_mspm0.sh
   ```

2. Find the last byte the image loads: the highest segment address plus its size, minus 1 (`tiarmreadelf -l`, or the `PT_LOAD` lines of the DSLite write). The G5187 image loads 12,672 + 96 + 192 = 12,960 bytes from address 0 (`logs/g5187-flash.log`), the same 12,960 as the size log, so the last byte is 12,959. The L2228 image loads 12,816 + 96 + 184 = 13,096 bytes (`logs/l2228-flash.log`), last byte 13,095.
3. Start the console capture first: `python3 host/capture.py <serial port> 115200 <log file> N` holds the port open.
4. Write the image: `IMG_END=12959 PROBE=<probe serial> OPENOCD=<openocd binary> CCXML=<DSLite target file> DSLITE=<DSLite binary> bash flash.sh <image.out> [slot-address]` (13095 for the L2228). The slot address is `0x1F000` on the G5187 and `0x3F000` on the L2228. The script blanks two 1 kB flash sectors (the learned CRC and the watchdog marker), writes the image through DSLite and lets it run. Expect `erased sectors ...` and `ffffffff ffffffff` for each sector, then `Program verification successful` and `Success` (`logs/g5187-flash.log`). The capture of that boot is run 1.
5. Check run 1: the log shows `STL boot reset_cause=26`, then `STL boot reset_cause=14`, then `S1` to `S10` all `PASS`, then `STL done` and the `TIME` lines (`logs/g5187-run1.log`). S5 prints `LEARNED <crc>`.
6. Runs 2 and 3: `PROBE=<probe serial> OPENOCD=<openocd binary> bash reset.sh` with the capture open. It blanks the marker sector, pulses NRST and leaves the chip running for 1.5 s. S5 prints `computed X stored X` with the same value (`logs/g5187-run2.log`).

## FAQ

- **S5 prints `FAIL computed 61BA0FA8 stored 55667788` on the first run of a new image.** The slot still held a word from an earlier image. Run `flash.sh`, which blanks it first (`logs/before-port-fix/g5187-run1-attempt0-nonblank-slot.log`). A stored value that is neither blank nor a complement pair stays a FAIL.
- **S1 prints `FAIL marker was 00000000; reset cause 29`.** This appeared on the second boot when runs 2 and 3 were reset with OpenOCD `reset run` (`logs/before-port-fix/g5187-attempt-openocd-reset-run2.log`). Cause not known. Use `reset.sh`, which pulses NRST, and S1 passes with cause 14.
- **S1 prints `FAIL marker was 00000000; reset cause 0` on the L2228.** The start-up code ran before the test and the register read 0 (`logs/l2228-run1-before-fix.log`). `port/stl_port_mspm0.c` now uses the HAL layer's saved `fr_reset_cause` when it exists, and the same run then reads cause 14 (`logs/l2228-run1.log`). Why the register read 0 is not known. The S1 limit is unchanged.
- **The G5187 logs in `logs/before-port-fix/`** are from the image before the reset-cause change. Logs outside that folder are from the final images.

## What is here

`src/` holds the tests and one March C- body used on real memory and on the faulty model. `port/stl_port_mspm0.c` is the chip part (the layer maps ST's `HAL_IWDG_Init` and `HAL_IWDG_Refresh` to WWDT0). `board/main.c` prints `S<n> <row> PASS|FAIL <detail>` at 115200 8N1, then the `TIME` lines. `run_host_tests.sh` runs the host proof. Proposed board FAQ and AGENTS lines: `BOARD-DOC-LINES.md`.

## What this does not show

- No fault was injected into the chip's own RAM, flash cells or clock. S6 flips one bit in a RAM copy of the flash, S8 feeds the clock judge a reading 20 percent high and S9 changes one stack-guard word; they test the judging code only. The March C- fault coverage is from the host model.
- The full March ran on a spare 1 kB array and the transparent March on a 64-word array, not on all of RAM, and not before the C runtime starts. A production start-up hook is not written.
- The CPU register test covers r0-r12, N Z C V, PRIMASK, MSP and LR. PSP and CONTROL are not tested.
- The reference CRC is learned in run 1 into a flash word, so run 1 proves nothing about the CRC; runs 2 and 3 compare a value the image computed against itself. The CRC covers the first 8 kB of the image, not all of it.
- The clock reference is the internal 32 kHz oscillator, so the tolerance is 10 percent and a 1 percent drift would pass.
- Three runs on one board of each type, at room temperature, one supply.

Next: patch the CRC into the image after linking instead of learning it, then rerun steps 4 to 6 and expect `S5 PASS computed X stored X` in all three runs.
