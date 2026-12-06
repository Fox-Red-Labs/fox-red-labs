# AM13 (LP-AM13E230): every port, cross-chip test and works-with cell on record

Generated from `portability/matrix.csv`, `site/data/ports.json`, `data/support-matrix.json`, `data/board-ids.json` and `data/results/<board>.csv`. Do not edit: change the source and regenerate.

Terms: [docs/vocab.md](../../../docs/vocab.md). Status words: Works (ran and did what it should), Should work (it builds, and only naming or build glue is in the way), Could work (some of it ran, and real effort is left), Not for this chip (the chip or its vendor software cannot). Boards: `am13e230`.

Counts: 15 ports, 8 cross-chip tests, 14 works-with cells.

## Ports

Code from another chip, vendor or framework brought to a board of this family (`site/data/ports.json`; the cards are in `docs/ports.md`). Rows: how many rows of the board's results file cite the port's code folder or write-up.

| Port | Status | Boards here | Key result | Write-up | Rows |
|---|---|---|---|---|---|
| A radar frame parser on the LP-AM13E230 and SK-TDA4VM | Works | am13e230 | A radar frame parser in 882 bytes of C gives the same output on the LP-AM13E230 and SK-TDA4VM as the Mac parser. | [`docs/experiments/2026-10-09-am13e230-radar-host-parser.md`](../../../docs/experiments/2026-10-09-am13e230-radar-host-parser.md) | _am13e230 none_ |
| C2000 current-loop code on the LP-AM13E230 | Works | am13e230 | The same current-loop step, trigger to new PWM, runs about twice as fast on the LP-AM13E230 as on the LAUNCHXL-F2800137. | [`docs/experiments/2026-10-11-current-loop-three-mcus.md`](../../../docs/experiments/2026-10-11-current-loop-three-mcus.md) | _am13e230 none_ |
| FT8 encoder and decoder (ft8_lib) on the LP-AM13E230 | Works | am13e230 | ft8_lib, the FT8 amateur-radio encoder and decoder, runs on the LP-AM13E230 from audio the host streams over the serial port: 33.7 kB of flash, 61.4 kB waterfall, one symbol of audio in 1.98 ms (81 times faster than live), a 15 s slot decoded in 0.37 to 1.54 s, and the same lines as the Mac build of the same code on 4 of 4 slots in each of 3 runs. | [`ports/ft8-lib/README.md`](../../../ports/ft8-lib/README.md) | [am13e230](../../../data/results/am13e230.csv) 13 |
| grblHAL on the LP-AM13E230 | Works | am13e230 | grblHAL, a G-code controller, runs on the LP-AM13E230 with a new minimal driver: 144.8 kB of flash, 32.8 kB of RAM, three axes of step and direction counted at the output pin, 33 of 33 host checks in each of 3 runs, 260 to 270 kHz kept at 90 percent delivery with every step counted. | [`ports/grblhal/README.md`](../../../ports/grblhal/README.md) | [am13e230](../../../data/results/am13e230.csv) 6 |
| h264bsd video decoder on TI microcontrollers | Works | am13e230 | h264bsd, an H.264 baseline decoder, runs unmodified on the LP-MSPM33C321A and LP-AM13E230 with every frame checksum equal to the Mac's. | [`portability/h264/SOURCE.md`](../../../portability/h264/SOURCE.md) | [am13e230](../../../data/results/am13e230.csv) 15 |
| MLPerf Tiny reference models on the LP-AM13E230 Cortex-M33 (TFLite Micro) | Works | am13e230 | All four MLPerf Tiny int8 reference models run on the Cortex-M33 through TFLite Micro, every output equal to the same sources on the Mac: keyword spotting 51.7 ms with CMSIS-NN kernels (238.8 ms reference) and 91.6 percent on 4,890 clips, image classification 218.5 ms (671.8 ms) and 87.3 percent, anomaly detection 4.2 ms (13.1 ms) per window, visual wake words 597.5 ms with reference kernels (arena 98.3 kB spanning data RAM and SRAM3, flash 377.6 kB). Unofficial, the NPU was not used. | [`ports/mlperf-tiny-tflm/README.md`](../../../ports/mlperf-tiny-tflm/README.md) | [am13e230](../../../data/results/am13e230.csv) 56 |
| MSPM0 DriverLib programs on the LP-AM13E230 | Works | am13e230 | MSPM0 DriverLib GPIO, UART and timer PWM programs run on the LP-AM13E230 with their app code unchanged and a 13-line shim header. | [`docs/experiments/2026-10-09-am13e230-mspm0-driverlib.md`](../../../docs/experiments/2026-10-09-am13e230-mspm0-driverlib.md) | _am13e230 none_ |
| Speex speech codec on the LP-AM13E230 | Works | am13e230 | Speex 1.2.1, the Xiph speech codec, runs on the LP-AM13E230 from 16-bit speech the host streams over the serial port: 122.5 kB of flash and about 16 kB of RAM; the chip's packets and decoded samples equal the Mac build of the same fixed-point code on 6,400 of 6,400 frames at 110 settings, and the codec checks passed in each of 3 runs (run 3 had one clock-check failure); narrowband quality 8 encodes in 38 percent of real time and decodes in 3 percent. | [`ports/speex/README.md`](../../../ports/speex/README.md) | [am13e230](../../../data/results/am13e230.csv) 88 |
| ST STM32G4 HAL examples on the LP-AM13E230 | Works | am13e230 | ST's STM32G4 HAL GPIO and UART examples run on the LP-AM13E230 through TI's HAL layer, with 3 and 7 lines added to ST's main.c. | [`docs/experiments/2026-10-09-am13e230-stm32g4-hal-layer.md`](../../../docs/experiments/2026-10-09-am13e230-stm32g4-hal-layer.md) | [am13e230](../../../data/results/am13e230.csv) 2 |
| STM32 UART DMA receive with idle-line interrupt (MaJerle stm32-usart-uart-dma-rx-tx) on TI boards | Works | am13e230 | MaJerle's STM32 UART DMA example answers every test packet at 115200 baud on the LP-MSPM0G3519, G5187, L1306, C1104 and MSPM33C321A. | [`docs/experiments/2026-10-19-stm32-usart-dma-port-matrix.md`](../../../docs/experiments/2026-10-19-stm32-usart-dma-port-matrix.md) | [am13e230](../../../data/results/am13e230.csv) 8 |
| TI AM13 Hall FOC adapted to DRV8376EVM | Works | am13e230 | TI's Hall FOC firmware drives a motor closed loop through a DRV8376EVM, unloaded at 12.4 V, on the LP-AM13E230. | [`am13e230/foc-drv8376/README.md`](../../../am13e230/foc-drv8376/README.md) | [am13e230](../../../data/results/am13e230.csv) 587 |
| Zephyr on the LP-AM13E230 | Works | am13e230 | Zephyr's hello_world reaches main and an image toggles the LED on the LP-AM13E230. | [`docs/experiments/2026-10-09-am13e230-zephyr-upstream.md`](../../../docs/experiments/2026-10-09-am13e230-zephyr-upstream.md) | [am13e230](../../../data/results/am13e230.csv) 1 |
| BoosterPack drivers (Educational MKII, Sharp128, Audio, Sensors MKII, NPU DSP) on LaunchPad kits of other families | Could work | am13e230 | Portable C cores for BoosterPacks ran: the Educational pack on the LP-MSPM0L1306 and LP-MSPM33C321A, the Sharp128 panel on the LP-MSPM0C1104, the Audio pack on the LP-AM13E230 and the Sensors pack on the LP-MSPM0G5187. The Educational, Sharp128 and Audio builds also build for the LP-MSPM0G3519, and the Educational and Sharp128 builds for the LP-MSPM0G3507. | [`portability/boosterpacks/edumkii/README.md`](../../../portability/boosterpacks/edumkii/README.md) | [am13e230](../../../data/results/am13e230.csv) 59 |
| CC1407P host driver built for nine TI boards | Should work | am13e230 | The same bare-metal build links in 10.2 to 10.3 kB of flash (Cortex-M0+ and Cortex-M33) on every board. RAM is 5.1 kB with the default 24 buffers and 2.1 kB with 4: the LP-MSPM0L1306 fits with 4, the LP-MSPM0C1104 does not fit even with 2. Size only; only the LP-MSPM0G5187 has sent a packet. | [`portability/cc1407p-host/README.md`](../../../portability/cc1407p-host/README.md) | [am13e230](../../../data/results/am13e230.csv) 3 |
| SimpleFOC motor-control library on the LP-AM13E230 with the DRV8376EVM | Should work | am13e230 | SimpleFOC 2.4.0 builds for the LP-AM13E230 with none of its files changed: 23.1 kB of flash, 160 lines of port code, and a 6.7 us (open loop) or 9.6 us (Hall velocity loop) pass on the 200 MHz core. The motor has not turned: the supply was off. | [`docs/experiments/2026-11-03-am13e230-simplefoc.md`](../../../docs/experiments/2026-11-03-am13e230-simplefoc.md) | [am13e230](../../../data/results/am13e230.csv) 8 |

## Cross-chip tests

Rows of [`portability/matrix.csv`](../../matrix.csv) whose source or target chip is in this family. Direction: in (code moved to this family), out (code moved from it), within (both ends here). The matrix's own verdict is beside the status word; the blocker column there names what stopped each one.

| Row | Direction | Layer | From | To | Test | Status | Matrix verdict | Key number | On silicon | Write-up and data |
|---|---|---|---|---|---|---|---|---|---|---|
| X8 | in | DriverLib | MSPM0 | AM13E230 | Three MSPM0 programs: GPIO toggle, UART print, timer PWM, built with a 13-line shim header | Should work | Should work | 3 tried: 3 unchanged, 0 with glue, 0 after edits; ran | yes | [`docs/experiments/2026-10-09-am13e230-mspm0-driverlib.md`](../../../docs/experiments/2026-10-09-am13e230-mspm0-driverlib.md) |
| X9 | in | Vendor HAL | STM32G4 HAL | AM13E230 | ST's own GPIO toggle and UART printf examples (STM32CubeU0, NUCLEO-U083RC) and two ST timer examples, through TI's STM32G4 HAL layer | Could work | Could work | 4 tried: 0 unchanged, 0 with glue, 2 after edits; ran | yes | [`docs/experiments/2026-10-09-am13e230-stm32g4-hal-layer.md`](../../../docs/experiments/2026-10-09-am13e230-stm32g4-hal-layer.md) |
| X31 | in | DriverLib | MSPM0G3519 | AM13E230 | SysConfig translated module by module (MSPM0 /ti/driverlib/GPIO, UART, SYSTICK, TIMER to AM13 /drivers/gpio, uart, systick, timer; pins from a header pool; UART on the backchannel) plus the 13-line shim and a generated alias header, app untouched: the 43 G3519 driverlib examples that use only GPIO, UART, SysTick, a timer and SYSCTL | Should work | Should work | 43 tried: 20 with glue; behavior verified | yes | _matrix row only_ |
| X34 | out | Plain C | AM13E230 | TDA4VM | The IWRL6432 radar frame parser written for the LP-AM13E230 (am13e230/radar-parser) built with the SK-TDA4VM's gcc on its Linux A72 and run on a recorded 60 s radar capture | Works | Works | 1 tried: 1 unchanged; behavior verified | yes | [`portability/everywhere/host-radar/README.md`](../../../portability/everywhere/host-radar/README.md) |
| X38 | in | DriverLib | MSP430FR2433 | AM13E230 | The same three MSP430FR243x examples rewritten for the LP-AM13E230 | Could work | Could work | 3 tried: 3 after edits; built | no | [`ports/msp430-to-mspm0/README.md`](../../../ports/msp430-to-mspm0/README.md) |
| X45 | in | Plain C | Zephyr host (TI's fork) | 9 TI boards (MSPM0, MSPM33, AM13, CC2340R5, CC2755P10) | The same CC1407P bare-metal host build linked for nine TI boards | Should work | Should work | 9 tried: 9 with glue; ran | yes | [`docs/experiments/2026-10-24-mspm33-mspm0-driverlib-both-ways.md`](../../../docs/experiments/2026-10-24-mspm33-mspm0-driverlib-both-ways.md) |
| X49 | in | Plain C | F2800137 | AM13E230 | One field-oriented current-loop step (foc.c, F28-style C, single precision, sine and cosine on each chip's TMU), the same file in every build, with a PWM-triggered ADC conversion starting each pass | Works | Works | 1 tried: 1 unchanged; behavior verified | yes | [`docs/experiments/2026-10-11-current-loop-three-mcus.md`](../../../docs/experiments/2026-10-11-current-loop-three-mcus.md) |
| X53 | in | Plain C app, per-layer glue | MSPM0L1306 (three-ways app) | 11 boards: G5187, G3519, C1104, MSPM33C321A, AM13E230, CC35X1, CC2755P10, CC2340R5, F2800137, AM62L (plus the L1306 rerun) | One application file (portability/three-ways/common/app.c: ADC average, a console line, LED toggle, once a second), unchanged, on each board through its cheapest layer | Works | Works | 11 tried: 11 unchanged, 11 with glue; behavior verified | yes | [`portability/three-ways/README.md`](../../../portability/three-ways/README.md) |

## Works with

Cells of `data/support-matrix.json` for this family: the compilers, build routes, operating systems, maker platforms and smart-home stacks, as the portability page shows them. Only cells that ran, built or cannot run on the chip are listed.

| Group | Row | Status | Note | Evidence |
|---|---|---|---|---|
| Compilers | TI's own compiler | Works | 100 built, 80 run | [`site/board-am13e230.html`](../../../site/board-am13e230.html) |
| Ways to build and flash | Terminal, no IDE | Works | 22 s to a changed blink | [`site/board-am13e230.html`](../../../site/board-am13e230.html) |
| Ways to build and flash | The frl tool | Works | AM13: 26 s, pattern checked on the pin, restore matched (2026-11-08) | [`docs/frl.md`](../../../docs/frl.md) |
| Operating systems | FreeRTOS | Works | Task switch 1.49 µs at 200 MHz | [`site/board-am13e230.html`](../../../site/board-am13e230.html) |
| Operating systems | Zephyr | Could work | Upstream main: hello_world builds, an LED image ran; Zephyr's blinky does not build (no GPIO driver) | [`docs/experiments/2026-10-09-am13e230-zephyr-upstream.md`](../../../docs/experiments/2026-10-09-am13e230-zephyr-upstream.md) |
| Operating systems | Linux | Not for this chip | Microcontroller; no Linux port |  |
| Maker platforms | ESPHome | Not for this chip | No ESPHome platform; the platforms cover only CC23xx, CC27xx and CC35xx | [`ports/esphome-ti/README.md`](../../../ports/esphome-ti/README.md) |
| Maker platforms | Arduino | Not for this chip | No core found 17 Oct 2026; only Energia-era TI cores exist (MSP430, MSP432, Tiva) | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | PlatformIO | Not for this chip | None in the registry 17 Oct 2026; its only TI platform is MSP430 | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | MicroPython | Not for this chip | Needs Zephyr first; the board file has no GPIO or serial driver | [`docs/experiments/2026-10-09-am13e230-zephyr-upstream.md`](../../../docs/experiments/2026-10-09-am13e230-zephyr-upstream.md) |
| Maker platforms | Rust (embassy) | Not for this chip | No crate found 17 Oct 2026; embassy-mspm0 covers MSPM0 only | [`data/toolchains/README.md`](../../../data/toolchains/README.md) |
| Maker platforms | MSP430 projects | Should work | Three examples build; the deep-sleep test locked the debugger out (cause not confirmed; the image's only wake source was the watchdog, which the SDK does not list for STANDBY), so none is checked | [`ports/msp430-to-mspm0/README.md`](../../../ports/msp430-to-mspm0/README.md) |
| Smart home | Matter | Not for this chip | No radio on the chip |  |
| Smart home | Thread | Not for this chip | No radio on the chip |  |

## Results files

Every number for a board of this family is a row in its results file (`data/README.md` has the columns). Counts by row status.

| Board | Rows | By status |
|---|--:|---|
| [am13e230](../../../data/results/am13e230.csv) | 1308 | measured 1228, waiting 30, failed 17, not_run 16, does_not_fit 9, computed 8 |
