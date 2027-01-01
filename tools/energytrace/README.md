# EnergyTrace on macOS from the command line

Capture current and energy from an XDS110 EnergyTrace debug probe on an Apple silicon Mac, with no CCStudio and no Rosetta 2. The scripts talk to the probe over USB through libusb and write CSV and JSON you can process yourself.

| What | Result, 2026-12-21 |
|---|---|
| LP-MSPM0L1306 onboard probe | Mean of three 10 s captures 1.989 mA, against 1.993 mA through CCStudio's own driver (0.2 percent) |
| LP-XDS110ET, 220 ohm on its 3.3 V output | 15.79 to 15.80 mA (nominal 15.0 mA, 5 percent part) |
| LP-XDS110ET, 10 kohm on its 3.3 V output | 0.341 to 0.342 mA (nominal 0.33 mA, 5 percent part) |

Method, raw captures and limits: [the experiment page](../../docs/experiments/2026-12-21-energytrace-native-usb.md).

## Run it

```
brew install libusb
python3 tools/energytrace/etcap.py --list
python3 tools/energytrace/etcap.py --serial <probe serial> --seconds 10 --csv out.csv --json out.json
```

`--list` prints each XDS110 on USB with its serial, read from its USB strings only; a probe that gives no serial is printed by hub port as not answering, one that would not open is printed with the libusb error (on Linux, usually the missing udev rule), and the command then exits non-zero. A capture prints the sample count, rate and supply, then the mean, minimum and maximum current and the energy.

- The MSPM0 LaunchPad kits' onboard probe (hardware id 0x28) samples at 2,000 a second and powers the board at `--mv` (default 3300).
- The LP-XDS110ET (hardware id 0x23, high dynamic range) samples at 256,000 a second at a fixed 3.3 V; its CSV has one row per millisecond. Set its TGT VDD jumper to XDS110: on External the meter sees no current.

A sleeping board ticks less often than the probe samples, and the probe sends a record only for a sample with a tick. `etcap.py` counts the missing samples as zero from the record's sample counter. Versions before 2026-12-31 averaged the records alone, so a mean below about 0.19 mA on the onboard probe read high. A single row can read slightly below zero.

## Files

| File | What it does |
|---|---|
| `etcap.py` | The command: lists probes, runs a capture, writes CSV and JSON |
| `xds110_usb.py` | The XDS110 USB commands over libusb |
| `charge.py` | Charge and energy from a capture's CSV, over a window and per successful reading, and a battery budget check. Refuses a capture with gaps. No probe needed |
| `delivery.py` | Sorts expected samples into timely, late, missing or indeterminate from a gateway's acceptance log, and gives the window energy per timely delivery. Withholds what clock error or an incomplete log cannot show. No radio or probe needed |
| `hdr.py` | Decodes the LP-XDS110ET's 24-bit stream and its two calibration lines |

`--backend ti` uses CCStudio's own driver library instead of libusb. It needs CCStudio installed and runs under Rosetta 2 on Apple silicon; it is there for comparison runs.

## Limits

One Apple silicon Mac, probe firmware 3.0.0.43, two probe types. Linux uses the same libusb calls but has not been run. Windows has not been run. Other boards were not run, including other MSPM0 LaunchPad kits and LP-EM boards on the LP-XDS110ET. The LP-XDS110ET was checked against unmetered 5 percent resistors, so its scale is confirmed to about 5 percent.

If something goes wrong, the experiment page's "If you see" list covers the errors met so far: a `-640` setup error, a probe that stops answering USB, 0.000 mA on a load, and flat calibration codes.
