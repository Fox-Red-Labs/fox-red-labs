# A `uart:` bus for ESPHome on the LP-EM-CC2755P10 and LP-EM-CC2340R5: builds; not run on a board

**Answer.** ESPHome's `uart:` component now builds for the lab's `cc27xx` and `cc23xx` platforms on TI's UART2 driver (SimpleLink Low Power F3 SDK 9.21.00.36), with the usual `tx_pin`, `rx_pin`, `baud_rate`, `data_bits`, `parity`, `stop_bits`, `rx_buffer_size` and `debug:` keys. The only tests are host tests (33 Python, 76 C++) against a fake of TI's UART2 driver that this lab wrote, and compiles: **no byte has crossed a real UART pin.** The component patches ESPHome's own `uart/__init__.py` in memory when ESPHome imports it, and refuses any file except the one from ESPHome 2026.9.1. On the CC2755P10 (Zigbee router) a bus costs 3.3 kB of flash and 0.9 kB of RAM, or 4.9 kB and 1.0 kB with ESPHome's `debug:` byte logger. The radar component `ti_mmwave_tracker` compiles for the CC2755P10.

Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. A **ring buffer** is RAM the driver fills with received bytes while the program is busy. The **FIFO** is the chip's own 8-byte receive buffer in front of the ring. **DIO** is a pin number on these chips. **UBSan** is a compiler check for undefined behavior.

## What was measured

Host and compile results only. Sizes are the image with the bus minus the same image without it. Every row and log: [RESULTS.md](RESULTS.md).

| What | Number | Builds |
|---|---|---|
| Bus on the CC2755P10 | 3.3 kB flash, 0.9 kB RAM | 3, same bytes |
| Same with the `debug:` byte logger | 4.9 kB flash, 1.0 kB RAM | 3, same bytes |
| Bus on the CC2340R5 end device (no logger) | 6.8 kB flash, 0.9 kB RAM; 3.0 kB RAM free | 1 each |
| Radar component on the CC2755P10 | 275.4 kB flash, 47.4 kB RAM, 114.6 kB RAM free | 1 |
| Python host tests | 33 of 33, 3 runs | |
| C++ host tests against the lab's fake UART2 | 76 of 76 checks, 3 runs | |
| Bad configs refused by `esphome config` | 8 of 8 | |

`EXPECTATION.txt` was written before the first compile. One number missed: RAM with `debug:` came out at 0.996 kB against 1.0 to 1.2 kB expected, 4 bytes short; the cause was not looked for. The other costs fell inside the expected ranges. The radar row is one build of a component another folder owns; its source may have changed since.

## What this does not show

- **No byte crossed a UART pin.** The fake UART2 was written from TI's header and `UART2.c`. The tests cover this class's logic (peek and read order, partial and failed writes, the stall limit, flush, error counting), not TI's driver or the chip.
- **The pins are not probed on the header.** DIO21 (TX, header pin 2) and DIO22 (RX, header pin 6) are UART1 pins in `ports/esphome-ti/components/cc27xx/pindata.json`, the only source for those header numbers. SysConfig accepted them (the build ran SysConfig and linked).
- **Untested risk: every read stops and restarts the receive DMA with interrupts off.** In TI's `UART2.c` (SDK 9.21.00.36), `UART2_getRxCount` (lines 87 to 104) and every `UART2_read` (lines 221 and 240) call `UART2Support_dmaStopRx`, then `UART2Support_dmaStartRx`. ESPHome calls `available()` on every loop pass, and one `read_array` makes up to 5 such calls. While the DMA is stopped, bytes wait in the 8-byte FIFO. A byte is lost only if the stop and restart outlast the FIFO: 8 bytes x 10 bits / 921,600 baud = 87 µs, and 700 µs at 115,200 baud (computed, not measured). TI's code shows no loss and nothing was measured, so this page does not call the bus safe at any baud rate. The host tests only count the calls.
- **Receive timing and overruns are unproven.** 256 bytes hold about 22 ms at 115,200 baud (arithmetic). Whether the Zigbee radio's interrupts keep that true at the radar's data rate is not measured. On overrun the driver drops the bytes that do not fit; this class counts them and logs the total at most once a second. It does not resynchronize.
- **Power.** The receiver is switched on in `setup()`, so from boot TI's driver blocks the standby modes. The current cost and end-device sleep are not measured.
- **`flush()` timing on the wire** is not measured.
- **Limits.** One UART peripheral per bus, 1,200 to 921,600 baud, no `flow_control_pin`. The CC2340R5 has one UART, the backchannel, so there `logger:` must be removed (the example uses DIO20 and DIO22, header pins 4 and 3, not probed on the header). A router image on the CC2340R5 was not built.
- **AddressSanitizer was not run.** An empty program built with it did not exit within 20 s on the build Mac, 3 times in 3 (`logs/asan-empty-program.txt`, machine under heavy load, cause not looked for), so the C++ tests use UBSan only.
- **The radar component** was only run on the host (`ports/esphome-radar-ti/README.md`); compiling shows the C++ builds, not a frame parsed from a radar.

## How it works

A Python hook patches ESPHome's `uart` module, a Python plan checks pins and writes one SysConfig UART2 instance per bus, and the C++ class `TiUartComponent` polls it. The patch applies only to the file with SHA-256 `0ae7b6d9...c621` (ESPHome 2026.9.1). For any other file ESPHome stops with a message naming the version found, the version expected and what to do. [DESIGN.md](DESIGN.md) has the mechanism, the other refusals, the six rejected alternatives (reasoned, not tried) and the C++ behavior.

## Use it

You need a Python 3.12 venv with `esphome==2026.9.1` and the TI tools from `ports/esphome-ti/README.md`. From the repository root:

1. `bash ports/esphome-ti-uart/tests/make_workdir.sh ~/uart-work` copies `ports/esphome-ti/components`, lays this folder's files over them, applies the three patches in `patches/` and copies the example YAMLs. Nothing under `ports/esphome-ti` changes.
2. `cd ~/uart-work`, then `<venv>/bin/esphome config frl-uart-debug.yaml` prints the config and ends without an error.
3. `<venv>/bin/esphome compile frl-uart-debug.yaml` ends with `INFO Successfully compiled program.` and `FLASH used 284354 B`; it took 18 s, 19 s and 20 s in three builds on the build Mac. The radar example is `frl-radar-cc27xx.yaml`.

```yaml
cc27xx:
  board: LP_EM_CC2755P10
logger:
  level: INFO            # keeps UART0, the backchannel; the bus takes UART1
uart:
  id: bus1
  tx_pin: DIO21          # header pin 2, not probed (pindata.json)
  rx_pin: DIO22          # header pin 6, not probed
  baud_rate: 115200
  rx_buffer_size: 256
  debug:                 # optional: logs bytes in hex
    direction: BOTH
```

## If you see this

| You see | Cause | Do |
|---|---|---|
| `NotImplementedError` from `esphome/components/uart/__init__.py` | Third-party behavior | ESPHome has no TI backend. Use the work folder from step 1 and list `cc27xx:` or `cc23xx:` before `logger:` |
| `tx_pin DIO11 cannot carry a UART TXD signal here; TXD pins: ...` | Setup or handling | Pick pins from the list in the message |
| `UART0 is the board's backchannel and the logger: block already uses it` | Chip limit on the CC2340R5 (one UART) | Use UART1 pins on the CC2755P10, or remove `logger:` |
| `tx_pin DIO3 is a line of the board's SPI flash` | Setup or handling | DIO3 and DIO4 are the flash lines on the CC2755P10; use the pins the message lists |
| `... is not the file ... was written for. Found ESPHome X ...; expected ESPHome 2026.9.1` | Third-party behavior | Install ESPHome 2026.9.1, or check the new file against the patch in `uart_ti.py` and update its two constants |
| `flush()` returned a timeout after a failed write | Our mistake (fixed here) | Use this version: failed writes are counted and logged |

Board-level problems: [cc2755p10/FAQ.md](../../cc2755p10/FAQ.md), [cc2340r5/FAQ.md](../../cc2340r5/FAQ.md). Lines proposed for them: `BOARD-DOC-LINES.md`.

## FAQ

**Does it edit ESPHome's files?** No. It changes the `uart` module in memory at import.

**Can DIO3 and DIO4 be the UART1 pins?** No. The pin table lists them as the SPI flash clock and data in, and the config check refuses them.

**Is it safe at 921,600 baud?** Unknown; see the untested DMA risk above.

## Where these facts come from

Checked 2026-12-14 on the build Mac: ESPHome 2026.9.1, TI F3 SDK 9.21.00.36 LTS, TI Arm Clang 5.1.1.LTS, SysConfig 1.26.3 (`logs/tool-versions.txt`). Reused from `ports/esphome-ti`: the platform, `periph.py`, `ti_build.py` and the logger's UART2 pattern. ESPHome's `uart/__init__.py`, `uart_component.h` and `.cpp` are used unchanged. The radar component in `ports/esphome-radar-ti` was compiled, not edited. Compile logs mask the work folder as `<work>`.

## Source and license

Three licenses, named in each file's SPDX line and in `LICENSE`: `GPL-3.0-only` for the three C++ files that subclass or link ESPHome's GPLv3 C++ runtime (`uart_component_ti.h`, `uart_f3.cpp`, `tests/test_uart_f3_host.cpp`), `MIT` for the Python, `BSD-3-Clause` for the YAML examples, scripts and test stand-in headers. ESPHome's own LICENSE puts its C++ runtime under GPLv3 and its Python under MIT. A firmware image from this folder links that runtime, so whoever ships it distributes code under GPLv3, and its maker reads the license terms. The TI SDK code it links has its own licenses.

## Next step

On a board: an LP-EM-CC2755P10 on an XDS110 probe and a 3.3 V USB serial adapter on header pins 2 and 6 and a ground pin. Flash `frl-uart-debug.yaml`, type into the adapter's terminal and read the hex lines, loop TX to RX, then the radar, then a continuous stream at 921,600 baud to test the DMA risk. All of it fits in one sitting at the bench.
