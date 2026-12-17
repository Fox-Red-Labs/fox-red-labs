# Results, Class B style self tests on the LP-MSPM0C1104

Terms: [vocab](../../docs/vocab.md). Source logs: `logs/run-summary.txt` (self test), `logs/clock-summary.txt` (clock study), `logs/size.txt` (size). Tested 2026-12-14. 1 kB = 1,024 bytes.

## Self test

| Run | done | passes | flash CRC computed / stored | mclk read through the 32 kHz reference | FCC count per 32 periods | Programming time |
|---|---|---|---|---|---|---|
| 1 | 0xC1A55B01 | 6, flow ok | 1EDC / 1EDC | 23,998,464 Hz | 23,436 | 19.13 s |
| 2 | 0xC1A55B01 | 6, flow ok | 1EDC / 1EDC | 23,996,416 Hz | 23,434 | 6.33 s |
| 3 | 0xC1A55B01 | 6, flow ok | 1EDC / 1EDC | 23,998,464 Hz | 23,436 | 6.39 s |
| flipped bit | 0xC1A55B00 | 5 (S3 FAIL) | 3CD8 / 1EDC | 23,998,464 Hz | 23,436 | 7.86 s |

Image: 2.4 kB of flash, 0 data, 0.4 kB bss (including the 192-byte stack).

## Clock study

SYSOSC timed by the Mac, 90 s windows. A timer on the CPU clock counts cycles in RAM and the Mac reads it twice over the probe's Tcl port (0.5 to 0.8 ms per read, about 0.002 percent of the window).

| Run | Window | SYSOSC by the Mac clock | FCC mean per 32 periods | Ratio (nominal 732.422) | Implied 32 kHz oscillator |
|---|---|---|---|---|---|
| 1 | 89.802 s | 24,139,824 Hz (+5,826 ppm) | 23,435.273 | 732.352 | 32,962.0 Hz |
| 2 | 89.802 s | 24,139,228 Hz (+5,801 ppm) | 23,434.060 | 732.314 | 32,962.9 Hz |
| 3 | 89.805 s | 24,138,971 Hz (+5,790 ppm) | 23,434.526 | 732.329 | 32,961.9 Hz |
