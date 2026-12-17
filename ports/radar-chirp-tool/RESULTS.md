# IWRL6432 chirptool: formulas and test vectors

Detail behind the [README](README.md). Checked 2026-12-14 on macOS with Python 3.13. No sensor was connected. Terms: [docs/vocab.md](../../docs/vocab.md).

## The formulas and where each comes from

| Quantity | Formula | Source |
|---|---|---|
| ADC sample rate | 100 MHz / `digOutputSampRate` | [S2] `c_DigOutputSampRate`; [T2] eq. 10 |
| Sampled bandwidth B | slope x samples / sample rate | [T2] eq. 8; [S3] `bandwidth` |
| Range resolution | c / 2B | [T1] eq. 3; [T2] eq. 9 |
| Range bin | c x fs / (2 S x pow2(N)) | [S3] `rangeStep` |
| Range bins | pow2(N) / 2 (real samples) | [S1] `numRangeBins` |
| Maximum range | IFmax x c / 2S, IFmax = 0.45 fs (long filter) or 0.40 fs (short) | [T1] eq. 1; [S2] `c_DfeFirSel` |
| Center frequency | start + B/2 + ADC start x slope | [S3] `centerFreq` |
| Velocity resolution (burst mode) | c / (2 x bins x fc x burst period) | [S3] `dopplerStep` |
| Velocity resolution (one burst) | c / (2 x chirps x fc x chirp cycle) / accumulation | [S3] `dopplerStep` |
| Maximum unambiguous velocity | step x bins / 2 (= lambda / 4Tc) | [S3] `dopplerUnit`; [T1] eq. 4 |
| Chirp cycle | idle + ramp end time | [S2] `w_BurstPeriodicity` |
| Interburst idle | burst period - chirps x accumulation x cycle | [T2] eq. 4 |
| Frame active, idle | bursts x burst period; frame period - active | [S2] `w_FramePeriodicity` |
| Minimum ramp end time | ADC start + N/fs + 10 (long) or 7 (short) samples | [T2] eq. 7 and sec. 3 step 3 |
| Virtual antennas | TX x RX | [S3] `numVirtualAntennas` |
| Angle resolution | lambda / (d x N columns x cos theta); TI's rule 2/N rad at d = lambda/2 | [T1] eq. 7 and 8; [T2] sec. 3 |
| Unambiguous angle | asin(lambda / 2d) | [T1] eq. 6 |
| Minimum idles | interchirp max(6 - TX start, 3.1) us (low power), interburst 95 us, interframe 135 us | [T2] sec. 1 idle table |

Sources: `[S1]` `mmw_cli.c`, `[S3]` `dpc/dpc.c` and `[S2]` `firmware/mmwave_dfp/common/dfp_sensor.h`, all in mmWave L SDK 05.05.04.02 (the demo source for `motion_and_presence_detection`); `[T1]` TI SWRA553A, Programming Chirp Parameters in TI Radar Devices (Feb 2020); `[T2]` TI SWRA754, xWRL6432 Low Power Radar - Power Optimization Techniques (Apr 2023). Every field's source is in `chirptool/cfg.py`; every formula's is in a comment in `chirptool/calc.py`.

## Test vectors

`python3 -m unittest` runs 28 tests in 3 runs (`logs/tests-run1.txt` to `logs/tests-run3.txt`), all passing. Each expected number is computed in the test with the formula written out.

| Vector | What must match | Result |
|---|---|---|
| Lab `people-count-250ms.cfg` | 0.1831 m, 64 bins, 11.72 m span, 6.136 m/s, 0.1918 m/s, 132 us interburst idle, 5.12 % active | matches; velocity agrees with the file's `trackingCfg` 61.4 and 191.8 |
| Lab `PresenceDetect-fastclear.cfg` | 0.0977 m, 1.018 m/s step, 232 us burst active with accumulation 4 | matches |
| Lab 1432 port cfg | 77 GHz center frequency 78.1144 GHz | matches; also reports the 2.418 mm spacing allows only +-53 deg at 77 GHz against `aoaFovCfg` +-70 |
| All 14 lab cfg files | parse with no field problem and no error; warnings per file in the README table | pass (`logs/warnings-lab-cfgs.txt`) |
| SWRA754 chirps 1 to 3 | range resolution 0.117, 0.234, 0.117 m; max range 1.5, 3, 1.5 m | match, with IFmax = 0.40 fs (see the FAQ) |
| SWRA754 ramp example | 58.2 us and 31.6 us minimum ramp, B = 1536 MHz | match |
| SWRA754 burst example | interburst idle 132 us | matches |
| SWRA754 angle rule | 28.6 deg azimuth, 57 deg elevation for the 4 x 2 array | match |
| SWRA553A Table 1 | resolution c/2B, max range IFmax c/2S, all four columns; max velocity for LRR, MRR, SRR | match to the printed precision |

The two TI numbers that the formula does not reproduce are in [FAQ.md](FAQ.md#ti-documents-against-the-formulas).

The values quoted from the SDK source were read in the SDK files named above; the SWRA553A and SWRA754 values were read from TI's PDFs (`https://www.ti.com/lit/pdf/swra553`, `https://www.ti.com/lit/pdf/swra754`).
