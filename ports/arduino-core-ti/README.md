# Can an Arduino board package for TI's LP-MSPM0G3507 and LP-EM-CC2340R5 build on TI's own drivers and run ordinary Arduino libraries?

Partly. Two board packages, `foxredlabs:mspm0` (LP-MSPM0G3507, TI's MSPM0 SDK DriverLib) and `foxredlabs:cc23x0` (LP-EM-CC2340R5, TI's SimpleLink F3 SDK drivers), install with `arduino-cli` and compile every sketch in this folder with TI Arm Clang. On the LP-MSPM0G3507, Blink, Serial, the delay and time calls, SPI (the chip's internal loopback), EEPROM in flash and a Servo pulse ran on the board on 2026-11-12. On the LP-EM-CC2340R5, Blink, Serial, SPI (internal loopback), an I2C bus scan, EEPROM in flash and the time calls ran. The calls that need a wire or a part (PWM, analog read, pin interrupts, I2C and SPI devices) only build: the wiring visit is open (below). Nothing in the Arduino libraries was edited; two libraries (Servo, EEPROM) are provided by the package. 24 of 25 popular libraries compile and link unmodified (22 before the 2026-11-13 core fixes); results in [library sweep](#library-sweep).

Terms: [vocab](../../docs/vocab.md). Earlier layers this builds on: [portability/arduino](../../portability/arduino/README.md) (a 649-line layer under Arduino_GFX, built by `build.sh`, not installable) and [the Zephyr-based core](../../portability/arduino/zephyr/README.md) (Blink and AnalogReadSerial). Built and run 2026-11-12 on an Intel Mac, macOS 15, Arduino CLI 1.5.1, MSPM0 SDK 2.11.00.07, F3 SDK 9.21.00.36 LTS, TI Arm Clang 5.1.1.LTS (C++17, no exceptions, no RTTI), SysConfig 1.27 (used once, for the CC2340R5 driver files). Sizes in bytes. 1 kB = 1,024 bytes.

## What each Arduino call does today

Status words: **bench-proven** (ran on the board, evidence in `logs/`), **builds** (compiles and links, not run or not checked on the board), **not done**. Date is the run date.

| Call | LP-MSPM0G3507 | LP-EM-CC2340R5 | How it is done |
|---|---|---|---|
| `pinMode` | bench-proven OUTPUT, 2026-11-12; input modes builds | bench-proven OUTPUT, 2026-11-12; `INPUT_PULLUP` and `INPUT_PULLDOWN` failed the check on DIO14 | DriverLib IOMUX calls; F3 `GPIO_setConfig` |
| `digitalWrite`, `digitalRead` | bench-proven, 2026-11-12 (read back an output pin) | bench-proven, 2026-11-12 (read back DIO14) | GPIO output and DIN registers |
| `attachInterrupt` | builds (needs the jumper) | builds (needs the jumper) | GPIO interrupt, `RISING`, `FALLING`, `CHANGE`; `LOW` and `HIGH` stop at a breakpoint |
| `analogRead` | builds (needs the jumper) | bench-proven only that it returns a number on a floating pin; value not checked | 12 bit ADC; `analogReadResolution` sets 1 to 12 bits |
| `analogWrite` | builds (needs the jumper) | builds; the duty check read 0 on four pins with no wire | edge-aligned PWM on TIMG8, 7, 6, 0 and 12; 490 Hz, `analogWriteFrequency` changes it. On the CC2340R5 four pins only (DIO14, 15, 11, 21) |
| `millis`, `micros`, `delay`, `delayMicroseconds` | bench-proven, 2026-11-12: `delay(100)` took 100,004 µs, `delayMicroseconds(500)` 503 µs | bench-proven, 2026-11-12: 100,001 and 500 µs | SysTick 1 ms and counter |
| `Serial` | bench-proven, 2026-11-12: banner and echo | bench-proven, 2026-11-12: banner (echo of typed text not seen in the log) | UART on the XDS110 backchannel, 115200 default, interrupt receive ring |
| `Wire` | builds; no device on the bus | bench-proven bus scan, 2026-11-12 (found 0x3C) | I2C controller only; target mode accepted and ignored |
| `SPI` | bench-proven, 2026-11-12: 64 bytes, a 16 byte buffer and `transfer16` through the chip's internal loopback | same result, 2026-11-12 | SPI controller; chip select is the sketch's pin |
| EEPROM (`EEPROM.h`) | bench-proven, 2026-11-12: a boot counter kept across ten resets and reflashes, write 1.77 ms | bench-proven, 2026-11-12: write 5.19 ms | last flash sector (1 kB shown); every changed write erases and rewrites the sector, so use it for settings |
| `Servo` (package copy) | bench-proven pulse, 2026-11-12: 1,472 µs for 90 degrees (1,472 expected), measured on the pin's own output; the servo was not wired | builds; the pulse check read 0 µs | any pin, 8 servos, timer interrupt (MSPM0). CC2340R5: the four PWM pins |

Open: `logs/cc2340r5-apicheck.log` shows the self-test restarting twice before it finished, cause not found; the numbers in it are from the final pass.

## The six proof sketches

Each one is a sketch in `examples/` or the library's own example. TI's nearest example is named where one exists; none of TI's examples has an Arduino API.

| Proof | Result | Nearest TI example |
|---|---|---|
| Blink (`examples/Blink`) | G3507: LED1 (PA0) half periods 986 to 991 ms over 6 s, read through the debugger. CC2340R5: DIO15 seen high and low | `gpio_toggle_output` (MSPM0 SDK, nortos driverlib); F3 `drivers/empty` |
| Serial echo (`examples/SerialEcho`) | G3507: banner and the echoed line `hello fox red`. CC2340R5: banner | `uart_echo_interrupts_standby`; F3 `drivers/uart2echo` |
| I2C library unchanged (`examples/Opt3001Light`, `examples/OledText`) | builds; waits for the wiring visit. The OPT3001 on the BP-BASSENSORSMKII was the first pick, but that BoosterPack is on another board; the OLED (SSD1306, Adafruit library) needs four wires. The HDC2010 library does not compile on any core: its header uses types before declaring them | `i2c_controller_rw_multibyte_fifo_poll`; F3 `drivers/i2ccontroller`. None reads these parts |
| SPI device (`examples/SharpDisplay`) | builds; waits for the wiring visit (BOOSTXL-SHARP128 stacked, Adafruit's SHARP Memory Display library) | `spi_controller_*`. None drives a Sharp panel |
| Servo (`examples/ServoSweep`) | builds; the pulse is bench-proven (table above); the servo itself waits for the wiring visit | none |
| NeoPixel ring (`examples/NeoPixelRing`) | **show() works (2026-11-13), the waveform is not checked on the pin.** Adafruit_NeoPixel 1.15.5 is unmodified; its only hook for a core it does not know is an external `psoc6_show()`, which `neopixel.cpp` provides (`Arduino.h` defines `ARDUINO_ARCH_PSOC6`). The CPU writes three 14-cycle slots per LED bit (the 110 and 100 patterns of the holiday-lights encoder) to the pin's GPIO set and clear registers, any pin. `strandtest` builds unchanged (6,632 B). On the board, 20 pixels took 20,762 core cycles against 20,160 designed (3 percent long, 1.30 us per LED bit); no scope, and the ring is not wired yet (wiring: PB8 J2 pin 15, 5V J3 pin 21, GND J2 pin 20) | none |

The stock Servo library (1.3.0) does not build for a new core: it has one timer file per architecture and stops with `#error "This library only supports boards with an AVR, SAM, SAMD, NRF52, STM32F4, Renesas, XMC, ESP32 or Zephyr core."`. This package ships its own `Servo` with the same class.

## What TI lacks

- No Arduino API on any TI SDK. Nearest pieces: DriverLib and the F3 drivers.
- MSPM0: no Arduino-style EEPROM (TI ships `eeprom_emulation_type_a` and `_b`, a different API) and no pin-to-timer map in DriverLib; the PWM table in `mspm0/variants/lp_mspm0g3507/pin_tables.h` is generated from the device header.
- CC2340R5: the pin and the peripheral are fixed at SysConfig time, so there is no run-time `pinMode` to a peripheral and PWM works on four pins; the I2C driver cannot send an address-only write, so the Wire scan probes with a one-byte read; the UART2 driver has no transmit flush, so `Serial.flush()` waits by time; no Arduino-style EEPROM (the package builds one on the NVS driver).

## Install

```bash
arduino-cli core install foxredlabs:mspm0 --additional-urls <url of package_foxredlabs_index.json>
arduino-cli compile -b foxredlabs:mspm0:lp_mspm0g3507 examples/Blink
arduino-cli upload  -b foxredlabs:mspm0:lp_mspm0g3507 examples/Blink   # needs OpenOCD settings, see platform.txt
```

The index URL does not exist yet: the package is not published. To try it locally: `./pack.sh` (MSPM0) or `PLATFORM=cc23x0 ./pack.sh`, then `python3 -m http.server 8765 --directory out` and use `http://127.0.0.1:8765/package_foxredlabs_index.json`. The package index and platform layout follow the Arduino CLI platform specification (https://arduino.github.io/arduino-cli/1.5/platform-specification/), checked 2026-11-12 by installing and compiling with Arduino CLI 1.5.1.

Two TI installs are needed on the build machine (free, myTI login): the MSPM0 SDK or the F3 SDK, and TI Arm Clang (`ti-cgt-armllvm`, inside CCStudio or standalone). Their paths are `ti.sdk.path` and `compiler.path` at the top of `platform.txt`; override them in a `platform.local.txt` beside it. The DriverLib archive and SDK headers are read from the SDK, not copied. Upload on the G3507 goes through OpenOCD (`upload.openocd.*` properties); the bench flashed with `tools/frl/frl.py flash` instead, which also backs up first.

## Build notes that cost time

- `tiarmclang` ignores a file with an unknown extension under `-E`, so the cpp flags carry `-x c++` (Arduino CLI preprocesses `Sketch.ino.cpp.merged`).
- Define `HOST` or ArduinoCore-API declares `atexit` and TI's `stdlib.h` rejects it. Link with `-Wl,-u,main`, or the TI C library's boot code finds no `main` in the core archive.
- A one-line function with a `static` local confuses Arduino CLI's prototype generator; write it on several lines.
- GPIO output pins have their input path switched on, so `digitalRead` of an output returns the pin level, as on an Uno.
- A one-shot MSPM0 timer re-armed from its own load event either stalls or storms; the Servo library uses a free-running timer and a compare interrupt.
- A flash wipe: `frl flash` on the CC2340R5 erases the whole chip first, so the board was backed up (read twice, identical) and restored afterward.

## Open

- Wiring still to do: NeoPixel ring on PB8, then `examples/NeoPixelRing`; stack the BOOSTXL-SHARP128 ([wiring picture](../../site/media/wiring/arduino-core-g3507.svg)), one jumper J2 pin 11 (PB16) to J1 pin 8 (PA27), the servo on J4 pin 39 (PB1), J3 pin 21 (5V) and J3 pin 22 (GND), and the OLED on J1 pins 1, 9, 10 and J2 pin 20. That unlocks attachInterrupt, PWM, analogRead, Wire, the SPI device and the servo on the G3507. The CC2340R5 needs header pin 18 (DIO11) to header pin 27 (DIO5).
- The CC2340R5 self-test restarts; the CC2340R5 `INPUT_PULLUP` check fails; the G3507 blink half period reads 991 ms, 0.9 percent short of 1,000 ms; cause unknown (suspected: the 32 MHz internal oscillator, which has no crystal behind it, or the debugger's clock).

## Library sweep

`tests/libsweep/run.sh mspm0|cc23x0` installs 25 widely used libraries from Arduino Library Manager (versions in `tests/libsweep/libs.txt`) into a throwaway folder and compiles one example of each, unmodified. Arduino publishes no download counts; the list is the 2019 Arduino Day top ten, the most starred libraries on arduinolibraries.info, and the families asked for. Builds only: a pass means compile and link, not that the part works. Raw results: `logs/libsweep-mspm0-before.txt` (original core), `logs/libsweep-mspm0.txt`, `logs/libsweep-cc23x0.txt`.

| Library | MSPM0 before | MSPM0 now | CC2340R5 now | Reason, where it failed |
|---|---|---|---|---|
| Adafruit NeoPixel, GFX, SSD1306, BusIO, Unified Sensor, BME280 | pass | pass | pass | NeoPixel builds on both; `show()` only works on the MSPM0 core. BusIO needed the port-register macros on the CC2340R5 core |
| DHT sensor library, LiquidCrystal, LiquidCrystal I2C, ArduinoJson, U8g2, OneWire, DallasTemperature | pass | pass | pass | |
| Servo (package copy), Stepper, AccelStepper, MFRC522, RTClib, TinyGPSPlus, Keypad, SD, Bounce2 | pass | pass | pass | |
| PubSubClient | **fail**: `strnlen` undeclared (TI libc) | pass | pass | core declares and defines `strnlen` |
| IRremote | **fail**: no timer code for this CPU | pass | **fail** | the library's STM32 branch needs a `HardwareTimer` class; `Arduino.h` defines `STM32F1xx` and `HardwareTimer.h` (TIMA0, 50 us) answers it. The CC2340R5 core has no such timer wrapper. Receive interrupt not run on a board |
| FastLED | **fail**: platform not recognized | **fail** | **fail** | its clockless LED output needs a timing path per chip family (no cycle counter on the Cortex-M0+); with the STM32 define now set it stops at "Unknown STM32 core" instead. Needs the NeoPixel path through its SPI or a FastLED platform port |

## Energia sketches

Energia is the Arduino-style tool TI LaunchPad kits used until its last release in December 2019; its cores cover the MSP430, MSP432 and Tiva C kits and none of the MSPM0 parts. The package answers the names Energia sketches expect: `RED_LED`, `GREEN_LED`, `BLUE_LED`, `YELLOW_LED`, `PUSH1`, `PUSH2`, an `Energia.h` that includes `Arduino.h`, and `Serial1` on UART1 at BoosterPack J1 pin 4 (PA8, TX) and J1 pin 3 (PA9, RX), the same header position Energia used.

`tests/energia-sweep/run.sh` compiles Energia's 101 built-in example sketches unmodified (Energia commit 7afdf1e, build only, 2026-11-14):

| Group | Builds | Of | What stops the rest |
|---|---|---|---|
| 01 Basics to 08 Display (the Arduino ladder) | 58 | 60 | `MIDI` has no sketch file of that name in Energia itself; `rekam1` needs `WiFi.h` |
| 09 Educational BoosterPack MKII | 16 | 26 | the LCD, OPT3001 and TMP006 libraries Energia bundled are not in this package |
| 10 MultiTasking | 2 | 15 | Energia's TI-RTOS task, event and semaphore classes; this core has no RTOS |
| All | 76 | 101 | |

Before the names were in the package the count was 68; results per sketch are in `tests/energia-sweep/results-package.tsv` (`results-asis.tsv` is the run before).

Three of them ran on the LP-MSPM0G3507 on 2026-11-14, unmodified: `Blink` (red LED on PB26, half periods 985 to 991 ms, read through the debugger, `logs/energia-blink.log`), `ASCIITable` (the table at 9600 baud, `logs/energia-asciitable.log`) and `DigitalReadSerial` (prints 1 with S2 released; nobody pressed the button, `logs/energia-digitalreadserial.log`). `Serial1` builds; nothing was wired to J1 pins 3 and 4, so it has not sent a byte on a pin.

## Core fixes from the sweep and the NeoPixel work (2026-11-13)

- `SPI.begin()` left the SPI configuration struct uninitialized: stack bytes landed in CTL0 and the chip sent 16-bit frames (found by timing 60 bytes at 424 us against 210 us expected, CTL0 read 0x0F then 0x1F). Fixed with a zeroed struct; the logs are `logs/g3507-spi-16bit-frames-before-fix.log`. Every real SPI device on the old core would have seen eight extra zero bits per byte.
- New: `tone`, `noTone` (TIMA0), `pulseIn`, `pulseInLong`, `shiftIn`, `shiftOut`, `strnlen`, `dtostrf`, `itoa` declarations, `cli`, `sei`, `DEFAULT`, `analogInputToDigitalPin`, `HardwareTimer`, and the `avr/io.h`, `avr/eeprom.h`, `util/delay.h`, `util/atomic.h` compatibility headers. `tests/avrcompat` compiles them together.
- SPI-fed NeoPixel output (`NEO_USE_SPI`, PB8) is in the file and off: SPI1 spends 133 cycles per byte against 112 for the bits, so a gap would open between bytes.
- tone, pulseIn and the sweep libraries were compiled, not run on a board.

## Files

`mspm0/` and `cc23x0/` are the two platforms (boards.txt, platform.txt, cores, variants, libraries); `examples/` and `tests/ApiCheck` are the sketches (`cc23x0/` has its own); `pack.sh` builds the archive and index; `bench/` holds the flash, serial and pin-timing scripts; `logs/` holds the raw bench logs.
