# CC35xx Wi-Fi (LP-EM-CC35X1): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `cc35x1`.

Counts: 10 ports, 3 cross-chip tests, 16 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| DNS ad blocker (sinkhole) on the LP-EM-CC35X1 | Works | cc35x1 | The LP-EM-CC35X1 answers DNS on UDP port 53: names on a blocklist get 0.0.0.0 and the rest is forwarded to your gateway. | [`docs/experiments/2026-10-20-cc35x1-dns-sinkhole.md`](../../../docs/experiments/2026-10-20-cc35x1-dns-sinkhole.md) | [cc35x1](../../../data/results/cc35x1.csv) 10 |
| Doom engine (doomgeneric and rp2040-doom's design) on the LP-EM-CC35X1 and the LP-MSPM33C321A | Works | cc35x1 | The rp2040-doom design plays all three shareware demos on the LP-EM-CC35X1 and the LP-MSPM33C321A, with frame checksums equal to a Cortex-M33 emulator. | [`docs/experiments/2026-10-20-doom-smallest-ti-chip.md`](../../../docs/experiments/2026-10-20-doom-smallest-ti-chip.md) | [cc35x1](../../../data/results/cc35x1.csv) 36 |
| ESPHome Wi-Fi device on the LP-EM-CC35X1 | Works | cc35x1 | A Wi-Fi ESPHome device runs on the LP-EM-CC35X1 with ESPHome's native API: a client on the board got 20 of 20 switch commands confirmed. | [`docs/experiments/2026-10-13-esphome-cc35xx-platform.md`](../../../docs/experiments/2026-10-13-esphome-cc35xx-platform.md) | [cc35x1](../../../data/results/cc35x1.csv) 7 |
| Matter thermostat over Wi-Fi on the LP-EM-CC35X1 | Works | cc35x1 | A Matter thermostat and occupancy sensor runs on the LP-EM-CC35X1, pairs into Apple Home and takes setpoint changes from the phone. | [`docs/experiments/2026-10-10-cc35x1-matter-thermostat.md`](../../../docs/experiments/2026-10-10-cc35x1-matter-thermostat.md) | [cc35x1](../../../data/results/cc35x1.csv) 28 |
| Nordic UART Service (Bluetooth LE serial) on the LP-EM-CC35X1 | Works | cc35x1 | A Nordic UART Service peripheral runs on the LP-EM-CC35X1 on TI's Zephyr: a Mac with bleak looped 200 random 1 kB blocks through it in each of 3 runs, every CRC32 matching (600 of 600), 20 bytes round trip in 59.8 ms (middle of the three run medians), 19.17 to 20.17 kB/s each way at ATT MTU 247 and a 15 ms interval, connect in 1.15 to 1.24 s; the image is 718.3 kB of flash. | [`ports/ble-uart-cc35x1/README.md`](../../../ports/ble-uart-cc35x1/README.md) | [cc35x1](../../../data/results/cc35x1.csv) 5 |
| uLisp Lisp interpreter on the LP-MSPM0G5187, LP-MSPM0G3507, LP-MSPM0G3519, LP-EM-CC2340R5, LP-EM-CC2755P10, LP-EM-CC35X1, LP-MSPM33C321A, LP-AM243 and LAUNCHXL-F2800137 | Works | cc35x1 | uLisp, an Arduino sketch, gives a Lisp prompt on the serial port of the LP-MSPM0G5187, LP-EM-CC2340R5 and LP-EM-CC2755P10: 19 of 19 REPL (type-and-run loop) checks pass on each. | [`ports/ulisp/README.md`](../../../ports/ulisp/README.md) | _cc35x1 none_ |
| Driver examples across the CC23xx, CC27xx and Wi-Fi SDKs | Should work | cc35x1 | All 33 driver examples the CC2340R5 and CC2755P10 both ship build for either board with byte-identical app source; 22 of 22 TI Drivers examples move between the F3 SDK and the Wi-Fi SDK unchanged in both directions. | [`portability/everywhere/README.md`](../../../portability/everywhere/README.md) | _cc35x1 none_ |
| ESP-IDF's http_request example builds for the LP-EM-CC35X1 through a 32-line shim and a translation table (not run) | Should work | cc35x1 | Espressif's http_request example (ESP-IDF v5.3.1) builds for the LP-EM-CC35X1 with 0 lines changed; a shim answers esp_log and esp_err and stubs the start-up calls (they return ESP_OK), and data/porting/esp-idf.json maps 21 groups of ESP-IDF calls to TI's SDK with every name checked. Not run: no image was flashed. | [`ports/esp-idf-shim/README.md`](../../../ports/esp-idf-shim/README.md) | [cc35x1](../../../data/results/cc35x1.csv) 2 |
| Holiday light show engine and the front-door light box: one plain-C engine on the LP-MSPM0G3507, the LP-MSPM33C321A with a sub-1 GHz radio pack, and (built only) the LP-EM-CC35X1 | Could work | cc35x1 | Twenty-five light modes and a schedule wrapper in plain C, a WS2812 and WS2811 driver on SPI, a signed sub-1 GHz command link and a Python hub for Home Assistant. It runs 100 pixels of a 12 V string on an LP-MSPM0G3507 and at a front door on an LP-MSPM33C321A; a WLED-compatible JSON API plus DDP builds for the LP-EM-CC35X1 and has not run. | [`portability/holiday-lights/README.md`](../../../portability/holiday-lights/README.md) | [cc35x1](../../../data/results/cc35x1.csv) 2 |
| MQTT over TLS client on the LP-EM-CC35X1 | Should work | cc35x1 | An MQTT 3.1.1 client over TLS 1.2 for the LP-EM-CC35X1 builds at 1,205.9 kB of flash and 473.1 kB of RAM, and its packet, wrong-CA and back-off behavior passes against a test broker on a Mac; it has not run on the board. | [`ports/mqtt-tls-cc35x1/README.md`](../../../ports/mqtt-tls-cc35x1/README.md) | [cc35x1](../../../data/results/cc35x1.csv) 2 |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X26 | in | TI Drivers | CC2340R5 | CC35X1 | Every TI Drivers example the F3 SDK and the Wi-Fi SDK ship under the same name (F3 app source in the Wi-Fi SDK project) | Works | Works | 11 tried: 11 unchanged; ran | yes | _matrix row only_ |
| X27 | out | TI Drivers | CC35X1 | CC2340R5 | Every TI Drivers example both SDKs ship under the same name (Wi-Fi SDK app source in the F3 SDK project) | Works | Works | 11 tried: 11 unchanged; behavior verified | yes | [`docs/experiments/2026-10-24-cc2340r5-cc35x1-driver-twins.md`](../../../docs/experiments/2026-10-24-cc2340r5-cc35x1-driver-twins.md) |
| X53 | in | Plain C app, per-layer glue | MSPM0L1306 (three-ways app) | 11 boards: G5187, G3519, C1104, MSPM33C321A, AM13E230, CC35X1, CC2755P10, CC2340R5, F2800137, AM62L (plus the L1306 rerun) | One application file (portability/three-ways/common/app.c: ADC average, a console line, LED toggle, once a second), unchanged, on each board through its cheapest layer | Works | Works | 11 tried: 11 unchanged, 11 with glue; behavior verified | yes | [`portability/three-ways/README.md`](../../../portability/three-ways/README.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Works | Blink, Matter, Wi-Fi | [`site/board-cc3551e.html`](../../../site/board-cc3551e.html) |
| Compilers | IAR Embedded Workbench | Not for this chip | No IAR examples or mention | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Compilers | Keil MDK | Not for this chip | No Keil projects | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Ways to build and flash | Terminal, no IDE | Works | 60 s edit to blink | [`site/board-cc3551e.html`](../../../site/board-cc3551e.html) |
| Operating systems | FreeRTOS | Works | TI's FreeRTOS blink, and CoreMark in a FreeRTOS thread at 160 MHz | [`data/results/cc35x1.csv`](../../../data/results/cc35x1.csv) |
| Operating systems | Zephyr | Could work | TI's fork (v3.7.0-ti-1.00.01_ga): hello_world and blinky link (65 kB flash); the signed-image step fails on Toolbox 4.3.23 |  |
| Operating systems | Linux | Not for this chip | Wi-Fi companion chip; Linux runs on the host; no Linux port |  |
| Maker platforms | ESPHome | Could work | Wi-Fi and native API answer; Home Assistant could not reach the board on the test network | [`site/project-esphome.html`](../../../site/project-esphome.html) |
| Maker platforms | Arduino | Not for this chip | No core found 17 Oct 2026; only Energia-era TI cores exist (MSP430, MSP432, Tiva) | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | PlatformIO | Not for this chip | None in the registry | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | MicroPython | Not for this chip | No port found | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | Rust (embassy) | Not for this chip | No crate found 17 Oct 2026; embassy-mspm0 covers MSPM0 only | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Code from other ecosystems | Wi-Fi provisioning over BLE | Works | CC35X1: TI's provisioning example joined from a Mac script in 7.13 s, 2 runs; the version that adds MQTT and saved credentials boots and advertises | [`cc35x1/RESULTS-cc35x1.md`](../../../cc35x1/RESULTS-cc35x1.md) |
| Smart home | Home Assistant | Could work | MQTT example answers a Mac; not in Home Assistant | [`site/project-wifi-sensor.html`](../../../site/project-wifi-sensor.html) |
| Smart home | Matter | Could work | Thermostat pairs into Apple Home only, with a test ID that is not certified; TI's light paired in 63 s | [`site/project-matter-device.html`](../../../site/project-matter-device.html) |
| Smart home | Thread | Not for this chip | Wi-Fi and Bluetooth only; no 802.15.4 |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [cc35x1](../../../data/results/cc35x1.csv) | 308 | measured 222, waiting 45, not_run 16, failed 16, does_not_fit 6, not_supported 2, computed 1 |
