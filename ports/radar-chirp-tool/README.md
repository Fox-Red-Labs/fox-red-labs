# IWRL6432 chirp configuration calculator: range, velocity and timing from a `.cfg` file

`chirptool` reads the chirp and frame commands of an IWRL6432 (or IWRL1432) `.cfg` file and prints range resolution, maximum range, velocity limits, frame timing, duty cycle and angle resolution, each with its source; given targets it proposes the fields. It uses only the Python standard library and runs offline. No sensor was connected, so nothing here was checked on hardware.

Terms: [vocab](../../docs/vocab.md), [FAQ](FAQ.md). A chirp is one frequency ramp; a burst is a few chirps; a frame is a set of bursts. The **IF filter** is the filter after the mixer that sets the highest beat frequency passed, so it limits maximum range. The **decimator** divides the 100 MHz ADC rate (first field of `chirpComnCfg`). A **Doppler bin** is one velocity step of the Doppler FFT. **BPM** is binary phase modulation, a way two TX antennas share a chirp. **Chirp accumulation** repeats a chirp inside a burst and adds the samples. A **virtual antenna** is one TX and RX pair. `[S1]` to `[T2]` are the sources listed in [RESULTS.md](RESULTS.md).

## What it does

- `chirptool explain <file.cfg>` names every field of `channelCfg`, `chirpComnCfg`, `chirpTimingCfg`, `frameCfg`, `sigProcChainCfg`, `rangeSelCfg`, `aoaFovCfg`, `antGeometryCfg`, `lowPowerCfg` and `trackingCfg` with its unit, prints the derived numbers, then warnings. Commands it does not interpret (`cfarCfg`, the tracker boxes, and so on) are listed as such.
- `chirptool design --range-res 0.1 --max-range 6 --max-speed 3 --frame-ms 100` enumerates the validated sample rates, filters and power-of-two sample counts, keeps the shortest ramp that meets the targets inside the documented limits, and prints the four command lines (`channelCfg`, `chirpComnCfg`, `chirpTimingCfg`, `frameCfg`) plus the same explanation. `--vel-res`, `--device 1432` (77 GHz part), `--start-freq`, `--tx-mask`, `--rx-mask` and `--out file.cfg` are optional.
- Warnings it can raise: a field outside its documented range, a frame or burst shorter than its chirps, ADC samples outside the ramp, a sweep outside the 57 to 64 GHz (or 76 to 81 GHz) band, idle times under TI's minimums, ramp excess under TI's 7 or 10 samples, ADC skip under `max(24, 3 us x rate)`, a sample rate TI did not validate, `rangeSelCfg` or `aoaFovCfg` wider than the chirp or the antenna spacing supports, and a `trackingCfg` (05.04 form) whose velocity numbers disagree with the chirp.

## Three commands, real output

Run from this folder with Python 3.13 on macOS. Full outputs are in `logs/`.

### 1. Explain the configuration the lab runs for people counting

```
python3 -m chirptool explain ../../iwrl6432boost/live/cfg/people-count-250ms.cfg
```

The derived-numbers part of `logs/explain-people-count.txt`:

```
== Derived numbers
Chirp
  ADC sample rate               6.25 MHz        [S2 c_DigOutputSampRate, T2 eq.10]
  ADC start delay               5.120 us         (skip samples / rate)  [S1, T2 eq.11]
  ADC sampling time             20.480 us         (samples / rate)  [T2 eq.13]
  whole ramp sweeps             1120.0 MHz, 60.5000 to 61.6200 GHz   [S2 h_ChirpRampEndTime band]
  swept bandwidth actually sampled  819.2 MHz, 60.7048 to 61.5240 GHz   (slope x sampling time)  [T2 eq.8, S3]
  center frequency / wavelength 61.1144 GHz / 4.909 mm   [S3 centerFreq]
Range
  range resolution              0.1831 m          (c / 2B)  [T1 eq.3, T2 eq.9]
  range bin                     0.1831 m, 64 bins, spans 11.72 m   [S3 rangeStep, S1 numRangeBins]
  max range the IF filter passes 10.55 m         (IF 2.812 MHz = 0.45 fs long filter)  [T1 eq.1, S2 c_DfeFirSel]
Velocity
  layout                        burst mode, 64 Doppler chirps -> 64 Doppler bins   [S3 dpc.c]
  velocity resolution           0.1918 m/s       [S3 dopplerStep, T1 eq.5]
  max unambiguous velocity      +-6.136 m/s      [S3 dopplerUnit, T1 eq.4]
Timing
  chirp cycle (idle + ramp)     34.00 us
  burst active / idle           68.00 us / 132.00 us   (interburst idle = period - chirps x cycle)  [T2 eq.4]
  frame active / idle           12.800 ms / 237.200 ms of 250.000 ms   [S2 w_FramePeriodicity]
  duty cycle                    frame active 5.12 %, ramps on 1.43 %, ADC sampling 1.05 %
Antennas
  virtual antennas              2 TX x 3 RX = 6   [S3 numVirtualAntennas]
  array                         4 columns x 2 rows, spacing 2.418 / 2.418 mm (X / Z)
  angle resolution at boresight azimuth 29.1 deg (TI's 2/N rule: 28.6), elevation 58.2 deg (57.3)   [T1 eq.7-8, T2 sec.3]
  unambiguous angle             +-90 deg azimuth, +-90 deg elevation   [T1 eq.6]

== Warnings (1)
WARN  decimator 16 (6.250 MHz) is not one of TI's validated sample rates [100, 80, 60, 50, 40, 25, 20, 15, 13, 10, 8]; the demo prints 'non-standard ADC sampling rates are not validated for spur performance' [S1 CLI_MMWaveChirpCommonCfg]
```

The file's own `trackingCfg 1 2 100 3 61.4 191.8 250` says 6.14 m/s and 191.8 mm/s; the chirp gives 6.136 and 0.1918, so the tool raises no tracker warning. The one warning is TI's own: the demo prints it too for decimator 16.

### 2. Explain a configuration that trips TI's advice

```
python3 -m chirptool explain ../../iwrl6432boost/eval/cfg/PresenceDetect-fastclear.cfg
```

The warnings part of `logs/explain-presence.txt`. This is TI's PresenceDetect profile with two lab changes (`minor2emptyThre` 20 to 6, a shorter motion-hold time, and `lowPowerCfg` 1 to 0, per the cfg file's header); neither touches the chirp:

```
== Warnings (2)
WARN  ramp ends only 0.60 us (7.5 samples) after the last ADC sample; TI asks for at least 10 samples (0.80 us) with the long filter [T2 sec. 3, step 3]
WARN  ADC skip 24 samples (1.92 us) is under TI's recommended minimum max(24, 3 us x fs) = 37.5 samples; shorter delays may give a less linear ramp [T2 sec. 3 note; S2 h_ChirpAdcStartTime]
```

### 3. Design a chirp for targets

```
python3 -m chirptool design --range-res 0.1 --max-range 6 --max-speed 3 --frame-ms 100
```

From `logs/design-brief.txt`:

```
== Targets: range resolution <= 0.1 m, max range >= 6 m, max speed >= 3 m/s, frame 100 ms
== Proposed lines (burst mode)
channelCfg 7 3 0
chirpComnCfg 8 0 1 256 4 24.1 0
chirpTimingCfg 6 38 0 73.25 60.5
frameCfg 2 0 406.6 32 100 0
lowPowerCfg 1    (the design assumes low-power modes on: interchirp idle minimum 6 us, T2 sec.1)
```

```
== Derived numbers
Chirp
  ADC sample rate               12.5 MHz        [S2 c_DigOutputSampRate, T2 eq.10]
  ADC start delay               3.040 us         (skip samples / rate)  [S1, T2 eq.11]
  ADC sampling time             20.480 us         (samples / rate)  [T2 eq.13]
  whole ramp sweeps             1765.3 MHz, 60.5000 to 62.2653 GHz   [S2 h_ChirpRampEndTime band]
  swept bandwidth actually sampled  1500.2 MHz, 60.7227 to 62.2228 GHz   (slope x sampling time)  [T2 eq.8, S3]
  center frequency / wavelength 61.4728 GHz / 4.880 mm   [S3 centerFreq]
Range
  range resolution              0.1000 m          (c / 2B)  [T1 eq.3, T2 eq.9]
  range bin                     0.1000 m, 128 bins, spans 12.80 m   [S3 rangeStep, S1 numRangeBins]
  max range the IF filter passes 10.24 m         (IF 5.000 MHz = 0.40 fs short filter)  [T1 eq.1, S2 c_DfeFirSel]
Velocity
  layout                        burst mode, 32 Doppler chirps -> 32 Doppler bins   [S3 dpc.c]
  velocity resolution           0.1875 m/s       [S3 dopplerStep, T1 eq.5]
  max unambiguous velocity      +-3.001 m/s      [S3 dopplerUnit, T1 eq.4]
Timing
  chirp cycle (idle + ramp)     30.10 us
  burst active / idle           60.20 us / 346.40 us   (interburst idle = period - chirps x cycle)  [T2 eq.4]
  frame active / idle           13.011 ms / 86.989 ms of 100.000 ms   [S2 w_FramePeriodicity]
  duty cycle                    frame active 13.01 %, ramps on 1.54 %, ADC sampling 1.31 %
Antennas
  virtual antennas              2 TX x 3 RX = 6   [S3 numVirtualAntennas]
  array                         no antGeometryCfg in the file: assumed 6 virtual antennas in one line at half a wavelength (2.440 mm); elevation not computed
  angle resolution at boresight azimuth 19.1 deg (TI's 2/N rule: 19.1)   [T1 eq.7-8, T2 sec.3]
  unambiguous angle             +-90 deg azimuth   [T1 eq.6]

== Warnings (0)
none
```

The proposal meets 0.1 m (it hits it exactly), 10.24 m of filter-limited range against 6 m asked, and 3.001 m/s against 3. It maximizes the burst period for the given speed target (the finest velocity resolution that speed allows) and does not minimize power; ask for fewer bursts or a shorter frame to shrink the duty cycle.

## Which lab cfgs warn

All 14 lab cfgs parse with no field error and all 14 print warnings (`logs/warnings-lab-cfgs.txt`). Each warning's source is in [FAQ.md](FAQ.md).

| Files | Warnings |
|---|---|
| `people-count-250ms`, `calibrated`, `ceiling-2.7m`, `wall-2m-tilt15` (live), `people-count-250ms.awrl6432`, `.iwrl6432`, `.iwrl6432aop` (family) | decimator 16 not a validated sample rate |
| `people-count-250ms.awrl1432`, `.iwrl1432` | decimator 16, and `aoaFovCfg` +-70 deg against +-53 deg unambiguous |
| `street-v1`, `street-v2`, `street-v3` | ADC skip 24 under the recommended 37.5 samples; `rangeSelCfg` 35.00 m against 33.75 m the IF filter passes (the tool's own rule) |
| `PresenceDetect-fastclear`, `PresenceDetect-hold12` (eval) | ramp excess 7.5 samples under 10; ADC skip 24 under 37.5 |

## What was checked

`python3 -m unittest` runs 28 tests in 3 runs (`logs/tests-run1.txt` to `logs/tests-run3.txt`), all passing. Each expected number is computed in the test with the formula written out. The formulas, their sources and every test vector are in [RESULTS.md](RESULTS.md). Two TI numbers differ from the formula and are explained, as far as the documents allow, in [FAQ.md](FAQ.md): SWRA754's 1.5 m maximum range (the formula with fs/2 gives 1.875 m) and SWRA553A's 35.3 km/h for USRR (the formula gives 35.06 km/h).

## Reused from this repo

The lab's `.cfg` files in `iwrl6432boost/` and `portability/radar-family/cfg/` are the test vectors, read in place. The 05.04 `trackingCfg` argument meaning comes from `docs/research/radar-demos-ti-side-2026-11-03.md` section 3. The parsers in `am13e230/radar-parser/` and `ports/radar-host/` read the output stream, not the configuration, so nothing from them is reused.

## Limits

- It explains and checks arithmetic. It has not been checked against a sensor's measured output.
- The field tables follow the 05.05.04.02 `motion_and_presence_detection` demo. The 05.04 demo images the lab also ran take more arguments on some commands (`trackingCfg`); only that one is handled. A field range the front end allows but the demo refuses (a sample count above the demo's cap) is flagged, as the demo would refuse it.
- `dfp_sensor.h` lists five receive high-pass corners in its macros and four in the structure text (175, 350, 700, 1400 kHz). The tool follows the structure text.
- `rampEndTime` and the idle and burst times are held at the CLI's 0.1 us resolution; the front end's finer high-resolution mode is not modelled.
- Maximum range is a filter limit, not an SNR limit. How far a person is seen depends on the radar range equation ([T1] eq. 2), which the tool does not evaluate.
- Angle resolution counts the columns of `antGeometryCfg` with the given spacing; without that command it assumes six antennas in a line at half a wavelength and says so. Elevation then is not computed.
- The designer picks the shortest ramp, 6 us idle, no TX offset, 2 TX in BPM, and 32 Doppler samples unless `--vel-res` says otherwise. It does not design the detection, tracking or clutter commands, and it does not minimize power.
- Minor-motion processing and chirp accumulation change what the demo does with a frame; only accumulation's effect on timing and velocity step is modelled.

## Not run

- Send a designed configuration to an IWRL6432BOOST and confirm the reported range bins (zero configuration errors, range bins and velocity as predicted). The designed `.cfg` is in `logs/design-brief.txt`.
- Compare the predicted range resolution with a corner reflector at a measured distance.

## Where these facts come from

Checked 2026-12-14 on macOS with Python 3.13 and the standard library only. mmWave L SDK 05.05.04.02 source files `mmw_cli.c`, `dfp_sensor.h` and `dpc.c`. TI SWRA553A (Feb 2020) and SWRA754 (Apr 2023) read as PDF text. Lab files under `iwrl6432boost/` and `portability/radar-family/cfg/`. Predictions made before the first run are in `EXPECTATION.txt`. Data: `RESULTS-ROWS.csv`, `PORT-ENTRY.json`, `logs/`. Board files: [iwrl6432boost/AGENTS.md](../../iwrl6432boost/AGENTS.md) and [iwrl6432boost/FAQ.md](../../iwrl6432boost/FAQ.md).

## Next

Run `python3 -m chirptool explain` on your own `.cfg`. To check it on a board, send it to the sensor and compare the reported range bins with the printed ones (see Not run).
