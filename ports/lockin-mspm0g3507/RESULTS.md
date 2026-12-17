# Lock-in on the LP-MSPM0G3507: all measured values

Three runs, 40 windows per point, from `logs/run1.txt` to `run3.txt`, tabulated by `host/analyze.py` into `logs/summary.txt`. Frequency is k x 100 Hz. Gain is ADC amplitude divided by swing (the DAC sine's peak height in codes). Values are means of the 3 run means. Terms are in [docs/vocab.md](../../docs/vocab.md). Read the limits in [README.md](README.md) first: one chip, one clock, no outside signal.

## Gain and phase against frequency, swing 1,500

| Frequency | Op amp path gain | Op amp phase minus expected, run means (degree) | Direct path gain |
|---|---|---|---|
| 0.5 kHz | 0.98232 | within 0.0014 | not run |
| 1 kHz | 0.98234 | within 0.0004 | 0.99777 |
| 2 kHz | 0.98240 | within 0.0014 | not run |
| 5 kHz | 0.98344 | within 0.0002 | 0.99814 |
| 10 kHz | 0.98361 | -0.267 to -0.282 | not run |
| 20 kHz | 0.98400 | -0.265 to -0.273 | 0.99829 |

Single 10 ms windows between 0.5 kHz and 5 kHz differ from the expected phase by up to 0.010 degree.

## Gain against swing (op amp path, then direct path)

| Swing | 1 kHz op amp | 10 kHz op amp | 1 kHz direct | 10 kHz direct |
|---|---|---|---|---|
| 1,000 | 0.99789 (spread 0.00017) | 0.99823 (0.00005) | 0.99791 (0.00004) | 0.99845 (0.00014) |
| 1,250 | 0.99733 (0.00012) | 0.99791 (0.00020) | 0.99769 (0.00011) | 0.99822 (0.00008) |
| 1,500 | 0.98221 (0.00049) | 0.98364 (0.00073) | 0.99772 (0.00009) | 0.99839 (0.00004) |

Spread is the largest minus the smallest of the three run means. Swings 100 to 600 are in `logs/summary.txt` section B.

## Phase against a known digital shift

1 kHz, swing 1,500, op amp path. Reading minus (shift minus 90 degrees), run means over 3 runs: 0 degrees shift 0.0000 to 0.0002; 45: 0.0036 to 0.0045; 90: -0.0020 to -0.0016; 180: -0.0005 to 0.0005; -90: -0.0016 to -0.0010; -45: -0.0044. Worst run mean 0.0045 degree; worst single window 0.011 degree.

## Noise, stimulus off (3 runs)

| Path | Raw rms (count) | Lock-in mean (count) | At 3.300 V assumed |
|---|---|---|---|
| Op amp buffer, DAC 2,048 | 0.973 (0.939, 1.003, 0.977) | 0.0661 | 784 uV raw, 53 uV lock-in |
| DAC straight to ADC | 2.367 | 0.1618 | 1,907 uV raw, 130 uV lock-in |
| Op amp gain 32, DAC 100 | 2.575 | 0.2244 | 5.7 uV lock-in referred to the input (181 uV / 32) |
| Op amp gain 8, DAC 400 | 1.604 | 0.1194 | 96 uV lock-in at the ADC |

DC read: 2,036.9 counts (op amp path) and 2,037.8 (direct) for DAC code 2,048.

## OPA gain steps

Consecutive ratios, 3-run means, nominal 2, same DAC swing for both gains of a pair:

| Pair | Ratio | Error (percent) |
|---|---|---|
| 2x / 1x | 1.9923 | -0.38 |
| 4x / 2x | 2.0000 | 0.00 |
| 8x / 4x | 1.9933 | -0.33 |
| 8x / 4x (second stimulus) | 1.9963 | -0.19 |
| 16x / 8x | 1.9942 | -0.29 |
| 16x / 8x (third stimulus) | 1.9930 | -0.35 |
| 32x / 16x | 1.9934 | -0.33 |

Single-run extremes of the 21 ratio errors (7 pairs, 3 runs): -0.44 and +0.03 percent. The stimuli sit below the DAC's specified output range (0.3 V to VDD minus 0.3 V, data sheet 7.17.4) for the higher gains.

## Timing

Sample interrupt, per-window means over all windows of 3 runs: 330 to 399 cycles at 80 MHz, counted from the first line of the handler to after the DAC write. Window-end sample: 0.99k to 1.06k cycles. Sine and cosine pair: 126 cycles from the table, 99 with MATHACL (`logs/trig-timing.txt`: about 275k and 221k cycles for 2,000 pairs, 22k loop overhead).

## Misses not on the README

- **Window-end interrupt.** It cost 0.99k to 1.06k cycles; the expectation was about 100 cycles over the typical 350 to 600. Copying the 64-byte state and restarting the window cost about 650. The typical sample cost 330 to 399, slightly under the expected range.
- **MATHACL.** Expected not to help. Per sine and cosine pair it is 27 cycles cheaper than the table, but the pair is about a third of the interrupt, so using it would save about 7 percent of it. It is not built in, so `lockin.c` stays free of chip code.
- **Flash size.** Expected 10.6 kB; the final image is 12.3 kB because the gain, timing and experiment commands came after the expectation.
- **Clipping at 16x and 32x.** Expected possible from the DAC below its specified output range; the ratios are -0.29 and -0.33 percent, like the others.

Host test limits: reference error 1.2 Q15 counts (0.5 + 0.15 + 0.5 from the table, interpolation and rounding; measured 1.05), amplitude on clean sines 0.2 count (sample rounding repeats every 50 samples and does not average out).

## What is here

| Part | What it is | Where |
|---|---|---|
| Library | 32-bit phase accumulator, reference from a 256-entry quarter-wave table with linear interpolation, products summed over a whole number of cycles, CORDIC for magnitude and phase. Integers only, no board code, no floating point, no division per sample | `lockin/lockin.h`, `lockin/lockin.c` |
| Host test | 44 checks on synthetic sampled sines of known amplitude, phase and added noise, including a window with 10.25 cycles | `host/test_lockin.c`, `host/run_tests.sh` |
| Board example | DAC sine, inside the chip to OPA1, then ADC1 channel 13, sampled at 50 kHz by TIMG0 through the event fabric; one result line per 10 ms window out of UART0 (PA10, PA11, 115200 8N1) | `board/main.c`, `board/lockin.syscfg` |
| Drivers | One script runs the measurement; one prints the tables | `host/measure.py`, `host/analyze.py` |

The data sheet (SLASEX6C, October 2025) lists the connections. DAC12's output is an input of OPA1's positive mux (Table 8-14, code 0x3) and ADC1 channel 0 reads it directly (Table 8-8). OPA1's output is ADC1 channel 13 (Table 8-8, Figure 8-2). The DAC output connection "connects using the PA15 pin", so keep anything external off PA15. Both routes ran: DAC to ADC1 channel 0, and DAC to OPA1 (P-mux DAC_OUT, M-mux ground, N-mux RTOP) to ADC1 channel 13 with OPA1's output pin disabled. No jumper is needed. DAC and ADC both use VDD as reference. The window is 500 samples, 10 ms.

## What it found about the OPA

Changing the OPA gain or the N-mux with the register calls while the OPA runs leaves its output stuck at the rail: with gains 2x, 4x and 8x set that way, the ADC mean read 4,091 counts and the lock-in amplitude 0.1 to 0.3 count (`logs/opa-inplace-vs-reinit.txt`, lines after `Y 1`, `Y 2`, `Y 3`). Disabling the OPA, writing the whole configuration with `DL_OPA_init`, setting the bandwidth, enabling it and waiting 25 us gave 49.9, 99.8 and 198.8 counts for a 25-code swing (same file, lines after `G 1`). Unity gain is N-mux RTOP; 2x to 32x are RTAP with the gain code.
