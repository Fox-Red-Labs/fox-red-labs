# Every measurement for the `uart:` bus on TI's UART2 driver, with its conditions and log

**Answer.** All rows are compile or host results from 2026-12-14; none is from a board. The summary is in [README.md](README.md). The rows are in `RESULTS-ROWS.csv`.

Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. Builds with ESPHome 2026.9.1, TI F3 SDK 9.21.00.36, TI Arm Clang 5.1.1, `-Oz -flto`, a Zigbee image with the logger on (CC2755P10) or off (CC2340R5). Sizes are in kB; the byte counts are in the logs and `RESULTS-ROWS.csv`. Size cost is the image with the bus minus the same image without it, from the linker's memory table. Builds 2 and 3 of each CC2755P10 image start from an empty build folder.

| Image | Flash used | RAM used | Builds | Logs |
|---|---|---|---|---|
| CC2755P10, no bus (`frl-uart-none.yaml`) | 272.8 kB | 38.7 kB | 3, same bytes | `logs/compile-none.txt`, `-run2`, `-run3` |
| CC2755P10, plain bus (`frl-uart-plain.yaml`) | 276.1 kB | 39.6 kB | 3, same bytes | `logs/compile-plain.txt`, `-run2`, `-run3` |
| CC2755P10, bus with `debug:` (`frl-uart-debug.yaml`) | 277.7 kB | 39.7 kB | 3, same bytes | `logs/compile-debug.txt`, `-run2`, `-run3` |
| CC2340R5 end device, no bus (`frl-uart-cc23xx-none.yaml`) | 222.7 kB | 32.2 kB | 1 | `logs/compile-cc23xx-none.txt` |
| CC2340R5 end device, bus with `debug:` (`frl-uart-cc23xx.yaml`) | 229.5 kB | 33.0 kB (2.96 kB free) | 1 | `logs/compile-cc23xx.txt` |
| CC2755P10 router with the radar component (`frl-radar-cc27xx.yaml`) | 275.4 kB | 47.4 kB (114.6 kB free) | 1 | `logs/compile-radar.txt` |

| Cost of a bus | Flash | RAM |
|---|---|---|
| CC2755P10, plain (3 builds) | 3.3 kB | 0.9 kB |
| CC2755P10, with `debug:` (3 builds) | 4.9 kB | 1.0 kB |
| CC2340R5, with `debug:` on RX (1 build each) | 6.8 kB | 0.9 kB |

Build times, `esphome compile` wall clock: none 38 s, 26 s, 28 s; plain 24 s, 24 s, 30 s; debug 20 s, 18 s, 19 s; CC2340R5 14 s and 18 s; radar 16 s.

| Test | Result | Logs |
|---|---|---|
| Python host tests (`tests/test_uart_ti.py`) | 33 of 33, 3 runs | `logs/test-run1.txt` to `test-run3.txt` |
| C++ host tests (`tests/test_uart_f3_host.cpp`, Mac clang, UBSan, fake UART2, ESPHome's real `uart_component.cpp`) | 76 of 76 checks, 3 runs | same |
| Bad configs refused by `esphome config` (`tests/config_refusals.sh`) | 8 of 8; 7 messages name the fix, the SWD-pin one does not | `logs/config-refusals.txt` |
| AddressSanitizer | not run: an empty program built with it did not exit within 20 s, 3 of 3 | `logs/asan-empty-program.txt` |
