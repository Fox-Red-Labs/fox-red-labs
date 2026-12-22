<!-- experiment
id: E375
board: LP-MSPM0L1306
date: 2026-12-21
status: works
reached: verified
line: EnergyTrace captures run natively on an Apple silicon Mac with no CCStudio and no Rosetta: tools/energytrace/etcap.py talks to the XDS110 over USB through libusb. On the LP-MSPM0L1306's onboard probe, the mean of three 10 s captures was 1.989 mA against 1.993 mA through CCStudio's driver (0.2 percent), with the same calibration counts and no read errors. The LP-XDS110ET (an HDR probe) streams 255.9k samples a second with no bad bytes and reads a 220 ohm load at 15.79 to 15.80 mA and a 10 kohm load at 0.341 to 0.342 mA.
stop: none
page: none
-->
# EnergyTrace on macOS and Apple silicon from the command line, no CCStudio: LP-MSPM0L1306 and LP-XDS110ET

**Short answer.** On the LP-MSPM0L1306, EnergyTrace runs from an Apple silicon Mac with only Python and libusb: no CCStudio install and no Rosetta 2. Its mean current is within 0.2 percent of CCStudio's own driver. The LP-XDS110ET's high dynamic range (HDR) stream also decodes: a 220 ohm resistor on its 3.3 V output reads 15.8 mA and a 10 kohm reads 0.34 mA, one load on each side of its 4 mA crossover.

Terms: [docs/vocab.md](../vocab.md) (EnergyTrace, XDS110, debug probe). **libusb** is the open-source library a program uses to talk to a USB device directly. The **hardware id** is a number the probe reports about itself: 0x28 for the onboard probe of the MSPM0 LaunchPad kits, 0x23 for the LP-XDS110ET. **TGT VDD** is the LP-XDS110ET's switch that picks the board's supply: XDS110 (through the meter) or External.

**Run it.**

```
brew install libusb
python3 tools/energytrace/etcap.py --list
python3 tools/energytrace/etcap.py --serial <probe serial> --seconds 10 --csv out.csv
```

`--list` prints each XDS110 on USB with its serial. A capture ends with a line like `<probe serial> (native backend): 20042 samples over 10.02 s at 2000 Hz, 3300 mV`, then the mean, minimum and maximum current.

**Tested on.** Apple M5 Pro, macOS 26.5.1, Python 3.15.2, libusb 1.0.30, XDS110 firmware 3.0.0.43, runs on 2026-12-21. CCStudio 21.0.1 was used only for the reference runs (`--backend ti`). Its older JSON files print the same firmware as `3.0.0.67`, because the old code printed the last byte, 0x43, in decimal.

**Question.** CCStudio's XDS110 driver for macOS is an Intel build, so EnergyTrace on an Apple silicon Mac needed Rosetta 2. Does the capture need CCStudio at all, and can the LP-XDS110ET be read the same way?

**Vendor position.** EnergyTrace is offered inside CCStudio and IAR, not as a standalone tool ([E2E thread 1215018](https://e2e.ti.com/support/wireless-connectivity/sub-1-ghz-group/sub-1-ghz/f/sub-1-ghz-forum/1215018/is-there-anyway-to-use-energytrace-without-code-composer-studio)). The tracker entry [EXT_EP-9143](https://sir.ext.ti.com/jira/browse/EXT_EP-9143), "Port stune to Linux and macOS", is closed as Won't Fix: "This was ported to Linux. There is no plan to support MacOS at this time." The [EnergyTrace page](https://software-dl.ti.com/ccs/esd/documents/xdsdebugprobes/emu_energytrace.html) of CCStudio's documentation says the measurements leave the probe through a USB bulk endpoint, so they can work without an IDE. All three were read on 2026-12-21.

**How it works.**

- **The commands.** Each request is `0x2A`, a 16-bit length and a command byte, sent to bulk endpoint 0x02. The reply comes back on 0x83 with an error code first. Samples stream from 0x87. This is the framing OpenOCD's `xds110.c` uses. The commands and replies of one capture, and the first sample reads, are in `usb-trace-commands.txt`.
- **The code.** `tools/energytrace/xds110_usb.py` sends those commands through libusb, and `etcap.py` uses it by default (`--backend native`). `--backend ti` keeps CCStudio's driver as the reference.
- **HDR.** `tools/energytrace/hdr.py` decodes the LP-XDS110ET's stream: 24-bit samples, 256k a second. The probe calibrates against three internal loads (open, 2200 ohm and 82 ohm), and current comes from two lines that meet at 4 mA.

**Results.**

| Probe | Backend | Runs | Samples per run | Read errors | Mean current per run |
|---|---|---|---|---|---|
| LP-MSPM0L1306 onboard probe, image on the chip unchanged | CCStudio driver, Rosetta 2 | 3 of 10 s | 20,041 to 20,042 | 0 | 1.997, 1.993, 1.989 mA |
| same | native | 3 of 10 s | 20,042 | 0 | 1.992, 1.988, 1.986 mA |
| LP-XDS110ET, TGT VDD on External | native, HDR | 2 of 3 s | 767,744 | 0 | 0.000 mA |
| LP-XDS110ET, TGT VDD on XDS110, 220 ohm on its 3.3 V output | native, HDR | 3 of 5 s | 1,279,744 | 0 | 15.794, 15.799, 15.803 mA |
| same, 10 kohm | native, HDR | 3 of 5 s | 1,279,744 | 0 | 0.342, 0.342, 0.341 mA |

- **L1306.** The three-run means are 1.993 mA through CCStudio's driver and 1.989 mA native, 0.2 percent apart. Single runs differ by up to 0.6 percent. Both backends read the same calibration counts: 78 at open and 15,515 at 2200 ohm, each over about 2k samples. The highest single sample is 45.6 mA (`ti-backend-run2.json`, `max_mA`); the others stay under 33 mA.
- **LP-XDS110ET.** The three calibration points rise as expected: ADC code -7,054 at open, 93,836 at 1.5 mA and 2,645,839 at 40.2 mA. The two slopes are 14.87 and 15.18 nA per code, 2.1 percent apart. With TGT VDD on External the board draws nothing through the meter, so 0.000 mA is the expected reading.
- **Known loads.** The resistors sit in the probe's 20-pin socket, pin 5 (the 3.3 V output the meter measures, per the probe's schematic) to pin 1 (ground). At 3.3 V the nominal currents are 15.0 mA and 0.33 mA; with a 5 percent part and the supply between 3.2 and 3.4 V, the expected windows are 13.8 to 16.3 mA and 0.30 to 0.36 mA. Both readings land inside them, and the three runs of each agree within 0.06 percent (220 ohm) and 0.35 percent (10 kohm). The resistors were not measured with a meter, so this checks the scale to the part tolerance, not better.

**If you see.**

- If you see `incompatible architecture (have 'x86_64', need 'arm64e' or 'arm64e.v1' or 'arm64' or 'arm64')` with `--backend ti`, CCStudio's driver is Intel only. The script starts itself again under Rosetta 2 for that backend; the native backend does not need it.
- If you see `probe refused a setup step` with `-640`, the setup bytes were in the wrong order. The probe expects `[mode][stream type][32-bit rate][0]`; with the rate right after the first byte it answers `-640` in 3 of 3 runs and the stream is broken (`setup-byte-order.log`).
- If the LP-XDS110ET stops answering USB, replug it. On 2026-12-21 it stopped once, after the DC-DC version command (0x22), which CCStudio's HDR path never sends. Eight other probes left USB about 30 s later, and whether the two are linked is not known (`data/recovery.json`, LP-EM-CC35X1 entry). Neither backend sends 0x22 to HDR probes any more (`xds110_usb.py`, and `etcap.py`'s CCStudio-driver path, which sent it until 2026-12-21 and left the probe hanging on close).
- If a load on the LP-XDS110ET reads 0.000 mA while calibration looks normal, the load is in the wrong row of the 20-pin socket. Seen from the front with the parts side up, the odd pins are the top row: pin 1 ground, pin 3 5 V (leave it empty), pin 5 the measured 3.3 V.
- If the three calibration codes are nearly equal (on 2026-12-21: -9,381, -9,370 and -9,372, `flat-calibration.json`), the meter sees none of its own test loads. Seat the TGT VDD jumper fully on XDS110; on 2026-12-21 that brought the codes back to about -7,000, 94,000 and 2,640,000.
- If the LP-XDS110ET comes back from a replug with a different USB serial, reload TI's firmware with `xdsdfu` from CCStudio's `ccs_base/common/uscif/xds110` folder: `-I <new serial> -m` to enter update mode, then, with only that probe in update mode, `-f firmware_3.0.0.43.bin -s <old serial> -r` (`xdsdfu-restore.log`).

**Limits.** Only the LP-MSPM0L1306's onboard probe (0x28) and one LP-XDS110ET (0x23) were run, on one Mac. The other MSPM0 kits use the same probe type, and Linux uses the same libusb calls, but neither has been run. `--power-cycle` and `--isolate` still need `--backend ti`. The HDR scale was checked with two 5 percent resistors, not a metered load, so it is confirmed to about 5 percent; the probe's 3.3 V output was not measured.

**Next.** A run on Linux, and a metered resistor to tighten the HDR scale check below 5 percent.

Evidence: [2026-12-21-energytrace-native-usb/](https://github.com/Fox-Red-Labs/fox-red-labs/tree/main/docs/experiments/2026-12-21-energytrace-native-usb). FAQ: [LP-MSPM0L1306 FAQ](../../mspm0l1306/FAQ.md) (Apple silicon, the -640 setup error), [LP-EM-CC35X1 FAQ](../../cc35x1/FAQ.md) (the LP-XDS110ET reading 0.000 mA, the probe that stopped answering). Earlier work: [E11, EnergyTrace in CCStudio on a Mac](2026-10-06-mac-energytrace-ccstudio.md).
