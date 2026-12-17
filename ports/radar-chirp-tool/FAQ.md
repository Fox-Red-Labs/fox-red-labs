# What do IWRL6432 chirptool's warnings and TI-document mismatches mean?

Questions a reader of `chirptool` output meets. Checked 2026-12-14 on macOS with Python 3.13, mmWave L SDK 05.05.04.02 source, TI SWRA553A (Feb 2020) and SWRA754 (Apr 2023). Terms: [docs/vocab.md](../../docs/vocab.md) and the Terms line of the [README](README.md). No sensor was connected for any answer here. All 14 lab cfgs warn; the per-file table is in the [README](README.md#which-lab-cfgs-warn).

**What caused it**, one tag per answer:

| Tag | Meaning |
|---|---|
| Tool or docs | The vendor's document, source or tool prints something that the formula or another vendor file does not give |
| Setup or handling | The cfg file, not the tool, holds the setting |
| Our mistake | A mistake in this repo's work |
| Unknown | Not found |

## Warnings

### `WARN decimator 16 (6.250 MHz) is not one of TI's validated sample rates [...]`. Is my cfg wrong?

 The `chirpComnCfg` first field (decimator) 16 gives 100 MHz / 16 = 6.25 MHz. The SDK's `mmw_cli.c` (`CLI_MMWaveChirpCommonCfg`) prints "non-standard ADC sampling rates are not validated for spur performance" for rates outside [100, 80, 60, 50, 40, 25, 20, 15, 13, 10, 8] MHz, and the tool repeats it. The lab's people-count, calibrated, ceiling and wall cfgs use 16, so they warn. Source: `logs/warnings-lab-cfgs.txt`.

### `WARN ADC skip 24 samples (1.92 us) is under TI's recommended minimum max(24, 3 us x fs) = 37.5 samples`

 SWRA754 section 3 gives the note; the tool applies it. At 12.5 MHz, 3 us x fs is 37.5 samples and the cfg skips 24. Source: `logs/explain-presence.txt`.

### `WARN ramp ends only 0.60 us (7.5 samples) after the last ADC sample; TI asks for at least 10 samples`

 SWRA754 section 3 step 3 asks for 10 samples with the long filter and 7 with the short one; the PresenceDetect profile leaves 7.5. Source: `logs/explain-presence.txt`.

### `WARN rangeSelCfg reports up to 35.00 m but the IF filter only passes 33.75 m of range`

 This rule is the tool's own, not a TI message. The long IF filter passes 0.45 fs of beat frequency, which is 33.75 m for the street cfgs (SWRA553A eq. 1), and `rangeSelCfg` asks for 35 m. Source: `logs/warnings-lab-cfgs.txt`.

### `WARN aoaFovCfg azimuth +-70 deg is wider than the unambiguous +-53 deg of this antenna spacing`

 The 1432 cfgs sit at 77 GHz with 2.418 mm spacing, so asin(lambda / 2d) gives 53 deg (SWRA553A eq. 6). Source: `logs/warnings-lab-cfgs.txt`.

## TI documents against the formulas

### SWRA754 prints a maximum range of 1.5 m; the tool says 1.875 m. Which is right?

 SWRA754 gives 1.5 m for 1.25 MHz, 50 MHz/us and 32 samples. The range FFT span fs/2 x c / 2S is 1.875 m. 0.40 fs x c / 2S gives 1.5 m, and 0.45 fs gives 1.6875 m. The note does not say which filter its table assumes. The tool prints the filter-limited value (0.45 fs for the long filter) next to the FFT span; its test uses 0.40 fs to match the printed 1.5 m. Source: `tests/test_chirptool.py`, `chirptool/calc.py`.

### SWRA553A Table 1 prints 35.3 km/h for USRR; the tool gives 35.06 km/h

 lambda / 4Tc at 77 GHz with Tc = 50 + 50 us gives 35.06 km/h. The other three columns match to 0.02 km/h. The document does not explain the 0.24 km/h gap, and it stays unexplained here. Source: `tests/test_chirptool.py`.

## Other

### My cfg has a `trackingCfg` with 7 values

 The tool follows the 05.05.04.02 demo. The 05.04 form (`trackingCfg 1 2 100 3 61.4 191.8 250`) takes velocity numbers that the tool compares with the chirp; only that form is handled. On a 05.05 image, cut it to its first 4 values (see `iwrl6432boost/FAQ.md`).

### The tool says a field is out of range but my demo accepts it

 The field tables follow `dfp_sensor.h` and the demo's CLI limits. `dfp_sensor.h` lists five receive high-pass corners in its macros and four in the structure text (175, 350, 700, 1400 kHz); the tool follows the structure text. Nothing was checked on a sensor, so a field the demo accepts but the tool flags is not a sensor result.
