# Sensor-fusion update cost, measured on the LP-MSPM0G3507 and LP-MSPM33C321A

One 9-axis update of the Fusion library takes 19.8k cycles (248 microseconds at 80 MHz) on the LP-MSPM0G3507 and 432 cycles (2.7 microseconds at 160 MHz) on the LP-MSPM33C321A. Each board ran the benchmark 3 times on 2026-12-14, and the cycles per update were the same in every run to the 0.1 cycle printed.

| Per update, `-Os` | LP-MSPM0G3507, Cortex-M0+, 80 MHz | LP-MSPM33C321A, Cortex-M33 with FPU, 160 MHz |
|---|--:|--:|
| 9-axis, steady | 19.81k cycles, 247.6 us | 431.6 cycles, 2.70 us |
| 6-axis, steady | 12.68k cycles, 158.5 us | 342.9 cycles, 2.14 us |
| 9-axis, start-up (rows 0 to 255) | 18.56k cycles, 232.0 us | 417.9 cycles, 2.61 us |
| 6-axis, start-up (rows 0 to 255) | 16.33k cycles, 204.2 us | 1.08k cycles, 6.77 us |
| Checksum of 1,024 9-axis results | `06e9a223`, as emulated | `b00c3c8d`, as emulated and as on the Mac |
| Checksum of 1,024 6-axis results | `a7b62de6`, as emulated | `b6c95fc5`, as emulated; the Mac's is `48b08d49` |

Terms: [vocab](../../docs/vocab.md). Board FAQs: [LP-MSPM0G3507](../../mspm0g3507/FAQ.md), [LP-MSPM33C321A](../../mspm33c321a/FAQ.md). The exact counts are in the rows file. Logs: `logs/board-<board>-run1.txt` to `-run3.txt`, `logs/board-<board>-summary.txt`. Rows: `RESULTS-ROWS.csv`.

## LP-AM243 and LAUNCHXL-F2800137, 2026-12-19

Both ran from RAM, 3 times, with nothing written to flash. `EXPECTATION-AM243X-F2800137.txt` was written before the first run.

| Per update, `-Os` | LP-AM243, Cortex-R5F, 800 MHz | LAUNCHXL-F2800137, C28x, 120 MHz |
|---|--:|--:|
| 9-axis, steady | 279.0 to 280.5 cycles, 0.35 us | 1.57k cycles, 13.07 us |
| 6-axis, steady | 210.2 to 212.1 cycles, 0.26 us | 1.14k cycles, 9.51 us |
| 9-axis, start-up | 303.7 to 304.3 cycles | 1.48k cycles |
| 6-axis, start-up | 421.0 to 422.2 cycles | 1.79k cycles |
| 9-axis checksum | `b00c3c8d`, the Mac's | `47c74182`, the Mac's for the same 256 rows |
| 6-axis checksum | `48b08d49`, the Mac's | `65c14bd1`; the Mac's is `c8f857e8`, with the same final quaternion |

| Expectation | Measured | |
|---|---|---|
| LP-AM243 9-axis 300 to 650 cycles | 279 | just below |
| LP-AM243 6-axis start-up 2 to 4 times steady | 2.0 times | at the edge |
| LP-AM243 9-axis checksum equals the Mac's | yes, and the 6-axis one | inside |
| LP-AM243 runs within 1 percent | within 0.9 percent | inside |
| C28x 9-axis 500 to 1.5k cycles | 1.57k | just above |
| C28x 9-axis result within 1e-6, bits not equal | bits equal | the bits were a miss, in the good direction |

- The C28x used a 256-row table that the benchmark repeats, because the full one does not fit in RAM. Compare its cycles with the other boards' as a size of cost, not to the percent.
- **The LP-AM243 image printed nothing at first.** The board file never called `Drivers_open()`, so the SDK's serial port stayed closed and the first character waited for ever. An image that only links cannot show this. Fixed in `boards/am243x/port.c`.

## What the numbers say, MSP boards

- **A 100 Hz 9-axis filter uses 2.5 percent of the Cortex-M0+** and 0.03 percent of the Cortex-M33 (computed from the steady cost).
- **The Cortex-M0+ takes 46 times as many cycles** as the Cortex-M33 for a 9-axis update, and 92 times as much time at these clocks.
- **The 6-axis call costs more during start-up on both.** It is 3.2 times its steady cost on the Cortex-M33 and 29 percent more on the Cortex-M0+. The emulator's instruction counts gave 3.5 times and 27 percent.
- **The Cortex-M0+ timing model was 11 percent low**: 17.6k cycles modelled, 19.8k measured. The model leaves out flash wait states (extra clocks the chip waits when it reads code from flash at 80 MHz). Whether they explain the whole gap was not tested.

## Against the written expectations

`EXPECTATION.txt` section D was written before the first build, `EXPECTATION-BOARD.txt` before the first flash.

| Expectation | Measured | |
|---|---|---|
| Cortex-M0+ 9-axis 12k to 40k cycles, then 18k to 28k | 19.8k | inside both |
| Cortex-M0+ 6-axis 7k to 24k | 12.7k | inside |
| Cortex-M33 9-axis 500 to 1.7k (from published counts for a different filter), then 300 to 700 | 432 | below the first, inside the second |
| Cortex-M33 6-axis 350 to 1.1k | 343 | just below |
| Cortex-M33 15 to 40 times fewer cycles | 46 times | above |
| Result bits equal the Mac's, 9-axis and 6-axis | Cortex-M33 9-axis yes, 6-axis no (572 of 1,024 updates equal); Cortex-M0+ no | miss on three of four, already found in the emulator |
| Runs agree within 0.1 percent | equal to 0.1 cycle | inside |

The board checksums equal the emulated ones, so the counts of equal updates come from the emulator (`logs/emu-mspm33c321a-Os.json`). The Cortex-M33's 6-axis difference, at most 1.2e-7, comes from the C library's `atan2f`, `sinf` and `cosf` during start-up: with the Mac's answers for those calls, all 1,024 match (`logs/emu-mspm33c321a-Os-host-trig.json`).

## Method and limits

- The cost is the best of 5 passes less the best pass of an empty loop (a loop that fetches the same input rows and calls nothing). Steady is rows 512 to 1,023, after the library's 3-second start-up phase. Start-up here is rows 0 to 255, so it is a 256-update figure, not the README's 300. The start-up figure also holds one library set-up call per pass, spread over 256 updates. Nothing prints inside a timed pass.
- The Cortex-M0+ counts cycles with SysTick, the timer built into every Arm core. The Cortex-M33 uses its DWT counter, a counter in the core that counts every clock.
- Built with TI Arm Clang 5.1.1.LTS, MSPM0 SDK 2.11.00.07, MSPM33 SDK 1.04.00.00 and SysConfig 1.28.0, and run from a Mac (macOS 26.5, Apple silicon).
- On the LP-MSPM0G3507 the Mac timed 3.71 s between the first and last pass lines, against 3.70 s of counted cycles at 80 MHz. That rules out a wrong clock, not an error of a percent or so. On the LP-MSPM33C321A the passes are too short for this check.
- One board of each type, one compiler and `-Os` only. The `-O2`, normal-square-root and moving-input images were not run. No energy was measured.

## Run it

Needs CCStudio on a Mac (the script finds TI's `xds110reset` there) and the probe's serial number, which `xdsdfu -e` lists. Build the image with the steps in [README.md](README.md), back up the board and flash `out-work/<board>-Os/fb.out` the way the board's guide says: [LP-MSPM0G3507](../../mspm0g3507/AGENTS.md), [LP-MSPM33C321A](../../mspm33c321a/AGENTS.md). Then, from this folder, with an empty `--out` folder (the script refuses to overwrite the kept logs):

```bash
mkdir -p out-work/board-logs
python3 host/board_run.py --serial <probe serial> --board mspm0g3507 --sum9 06e9a223 --out out-work/board-logs
python3 host/board_run.py --serial <probe serial> --board mspm33c321a --sum9 b00c3c8d --out out-work/board-logs
```

You should see one line per run, such as `run 1: PASS done=True clock_hz=80000000 sum9=06e9a223 ...`, then `3 of 3 runs passed`. The script resets the board through its probe before each run and checks only the 9-axis checksum.

Both boards were restored afterwards. Main flash read back equal to the backup, and NONMAIN (the chip's configuration flash region) was unchanged (`logs/board-<board>-backup-restore.txt`). On the LP-MSPM0G3507, OpenOCD's own verify failed after the restore, and its message text was not saved; the separate read-back matched. Tag: Unknown (suspected: Third-party behavior), the same as in [the board FAQ](../../mspm0g3507/FAQ.md).

Next: the same run on the other four images (`-O2`, normal square root, moving input) is not done; their emulated instruction counts are in [RESULTS.md](RESULTS.md).
