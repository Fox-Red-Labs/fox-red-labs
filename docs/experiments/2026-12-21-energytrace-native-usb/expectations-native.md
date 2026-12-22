# Expectations before the native captures (2026-12-21)
Same board, probe and image as the three ti-backend captures on 2026-12-21 (<probe serial>, means 1.997/1.993/1.989 mA, cal raw 1:[15515,2022] 0:[78,2022]).
- Native backend, arm64 Homebrew Python, no Rosetta: opens, info gives fw 3.0.0.43, hw id 0x28, et_type 2.
- Calibration raw within 1 count of the ti backend.
- 10 s gives about 20,040 samples, 0 read errors.
- Means within 1 percent of the ti-backend means (1.99 mA).
- Afterwards the ti backend still opens the probe (native close leaves it usable).
