# Expectations before the first HDR run (2026-12-21)
Probe <probe serial> (LP-XDS110ET, hw id 0x23, fw 3.0.0.43), carrying the LP-EM-CC35X1 with TGT VDD on EXT (board powered from its own USB-C, not through the meter).
- 0x30 0, 0x31 1, 0x1D [1][0][48000][0] all return 0.
- Calibration codes 0, 4, 1 return n > 0 and mean ADC code rising: open < 2200 ohm < 82 ohm. Points 0, 1.5 mA, 40.2 mA.
- Stream: a 0x21 config record, then 0x60 analog blocks; about 256,000 analog samples per second, so 3 s gives roughly 700,000 to 770,000 after the 256 skipped; no bad bytes.
- Current near zero (well under 1 mA), because the meter's supply is switched away from the board. A reading of several mA would mean the supply switch or the decode is not as expected.
