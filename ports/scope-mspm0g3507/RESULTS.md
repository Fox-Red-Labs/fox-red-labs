# LP-MSPM0G3507 oscilloscope library: all measured rates and tables

The summary is in [README.md](README.md). Terms: [docs/vocab.md](../../docs/vocab.md). Every number comes from `logs/run1.txt` to `logs/run3.txt` (three runs of `host/measure.py`, a chip reset before each) on one board on 2026-12-14. 1 kB = 1,024 bytes; 1 count = one ADC step. The signal is the chip's own 100 kHz DAC sine, so this is a self-test.

## Rate table

12-bit unless noted; fit window 256 frames; each cell lists run 1 / 2 / 3. "Passed" means the fitted frequency came out at 100,000 Hz within 0.3 percent. A fitted 99,000 or 101,000 Hz is the edge of the search window, so the fit failed.

| Bits | Sample clocks | Timer rate Msps | Trip-timed Msps | Fitted frequency, Hz | Sine-fit residual, counts | Passed |
|---|---|---|---|---|---|---|
| 12 | 20 | 0.500 | 0.500 / 0.500 / 0.500 | 99999.6 / 99999.4 / 100000.1 | 4.96 / 9.46 / 2.27 | yes / yes / yes |
| 12 | 2 | 1.000 | 1.000 / 1.000 / 1.000 | 100000.0 / 99999.3 / 99999.9 | 2.47 / 2.44 / 17.40 | yes / yes / yes |
| 12 | 2 | 1.333 | 1.333 / 1.333 / 1.333 | 99995.3 / 99999.8 / 100005.7 | 80.74 / 81.05 / 118.32 | yes / yes / yes |
| 12 | 2 | 1.667 | 1.667 / 1.667 / 1.667 | 100000.3 / 100002.2 / 100003.6 | 90.04 / 116.65 / 101.83 | yes / yes / yes |
| 12 | 2 | 2.000 | 2.000 / 2.000 / 2.000 | 100004.0 / 99999.2 / 99997.5 | 111.22 / 72.40 / 99.88 | yes / yes / yes |
| 12 | 2 | 2.500 | 2.500 / 2.500 / 2.500 | 100004.1 / 99997.4 / 99991.3 | 114.90 / 86.87 / 114.87 | yes / yes / yes |
| 12 | 2 | 2.857 | 2.852 / 2.788 / 2.852 | 101000.0 / 99000.0 / 101000.0 | 183.83 / 189.11 / 186.07 | no / no / no |
| 12 | 2 | 3.333 | 3.167 / 3.167 / 3.333 | 100053.2 / 100033.7 / 101000.0 | 114.81 / 109.88 / 393.98 | yes / yes / no |
| 12 | 2 | 4.000 | 3.500 / 4.000 / 3.500 | 100018.7 / 99975.7 / 99000.0 | 100.33 / 110.13 / 689.46 | yes / yes / no |
| 10 | 2 | 2.000 | 2.000 / 2.000 / 2.000 | 100000.3 / 100004.3 / 99997.8 | 8.32 / 27.49 / 25.00 | yes / yes / yes |
| 8 | 1 | 2.000 | 2.000 / 2.000 / 2.000 | 100002.8 / 99995.8 / 99996.8 | 6.65 / 7.09 / 4.86 | yes / yes / yes |
| 8 | 1 | 3.333 | 3.331 / 3.320 / 3.333 | 99905.9 / 101000.0 / 101000.0 | 6.90 / 22.98 / 25.13 | yes / no / no |
| 8 | 1 | 5.000 | 2.500 / 2.500 / 2.500 | 99000.0 / 99992.1 / 99000.0 | 14.56 / 6.87 / 7.33 | no / yes / no |

The sine-fit residual jumps between 1 Msps (2.3 to 17.4 counts) and 1.333 Msps (81 to 118 counts) at 12 bits, while the fitted amplitude stays near 985 counts. The "Passed" column checks only the frequency. See "Odd numbers" in the README.

## Frequency response

Run 1, 2 Msps, 1,000-code sine from the DAC, ratio to the 10 kHz amplitude. The sinc column is the loss of a 1 Msps DAC staircase alone; corrected is measured minus sinc.

| Hz | Ratio dB | Staircase dB | Corrected dB | Residual, counts |
|---|---|---|---|---|
| 10,000 | 0.00 | 0.00 | 0.00 | 13.87 |
| 100,000 | -0.11 | -0.14 | 0.03 | 110.95 |
| 200,000 | -0.44 | -0.58 | 0.14 | 218.88 |
| 240,000 | -0.84 | -0.84 | 0.00 | 221.67 |
| 260,000 | -1.23 | -0.99 | -0.24 | 183.60 |
| 280,000 | -0.99 | -1.15 | 0.16 | 283.84 |
| 300,000 | -1.82 | -1.33 | -0.50 | 171.68 |
| 400,000 | -1.81 | -2.42 | 0.61 | 417.36 |

The highest frequency within 1 dB was 280,000 Hz in run 1, 260,000 in runs 2 and 3.

## ENOB per run

5 kHz sine, 1,895 counts peak, 500 ksps, 20 captures per run.

| Run | Median bits | Mean bits | Worst capture bits | Mean residual, counts |
|---|---|---|---|---|
| 1 | 8.94 | 8.08 | 5.30 | 6.64 |
| 2 | 8.40 | 8.07 | 5.63 | 6.09 |
| 3 | 7.73 | 7.65 | 5.78 | 8.78 |

## Other single readings

- Sine-fit residual of one 1 Msps capture in the ENOB step: 2.74, 28.59 and 2.86 counts in runs 1, 2 and 3.
- Ramp (10 kHz, 30-code steps): residual about the line 45.2, 2.6 and 7.3 counts in runs 1, 2 and 3; a 30-code staircase alone is 8.7. Not explained.
- Captures that came back `OVERWRITTEN` and were retried: 13, 9 and 12 in runs 1, 2 and 3.
- UART, one 1,024-frame buffer: 2.2 kB, 27,487 to 27,488 microseconds in all runs; decimated by 4: 0.6 kB in 8,092 to 8,096 microseconds.
