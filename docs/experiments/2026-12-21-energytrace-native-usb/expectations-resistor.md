# Expectations before the resistor runs (2026-12-21)
Probe <probe serial> (LP-XDS110ET, hw id 0x23, fw 3.0.0.43), nothing plugged into its 20-pin socket except one resistor from pin 5 (LP_VDD, the measured 3.3 V output, SPRR479 schematic) to pin 1 (GND). TGT VDD jumper on XDS.
- 220 ohm (5 percent part): 3.3 V / 220 = 15.0 mA; with output between 3.2 and 3.4 V and resistor tolerance, 13.8 to 16.2 mA. Above the 4 mA crossover, so the upper calibration line is used.
- 10 kohm (5 percent part): 0.33 mA; 0.30 to 0.36 mA. Below the crossover, lower line.
- Mean steady within a run, spread across three runs under 2 percent. A reading near 0 mA means the leads are in the wrong holes, not a decode fault.
- The ohmmeter value of each part is not known (no meter reading taken), so the check is against nominal value and tolerance.

## Outcome
- First attempts read 0.000 mA: the resistor sat in the socket's even-pin row (the odd pins are the top row seen from the front, parts side up), and later the TGT VDD jumper was off XDS110, which made the calibration codes flat. Both are setup faults and those runs are not kept.
- Kept runs, jumper on XDS110, resistor in pins 1 and 5: 220 ohm 15.794, 15.799, 15.803 mA; 10 kohm 0.342, 0.342, 0.341 mA. Both inside the windows above. One 10 kohm run jumped to 127 mA mid-capture (the resistor was handled) and was rerun.
- The 220 ohm window above was cut short: 3.4 V / (220 x 0.95) is 16.3 mA, so the window is 13.8 to 16.3 mA. The readings sit inside either version.
