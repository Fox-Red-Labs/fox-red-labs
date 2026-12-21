# Arduino board packages for the LP-MSPM0G3507 and LP-EM-CC2340R5

Two Arduino board packages, `foxredlabs:mspm0` (LP-MSPM0G3507, on TI's MSPM0 SDK DriverLib) and `foxredlabs:cc23x0` (LP-EM-CC2340R5, on TI's F3 SDK drivers), build Blink, SerialEcho and the ApiCheck self-test with TI Arm Clang. Blink, Serial, the time calls, SPI (the chip's internal loopback) and EEPROM ran on both boards. On the CC2340R5, `INPUT_PULLUP`, the `analogWrite` duty check and the Servo pulse check failed. PWM, analog read, pin interrupts and I2C and SPI devices have not run on either board, because they need a wire or a part. Of 25 popular Arduino libraries, 24 compile unmodified on the MSPM0 core and 23 on the CC2340R5 core, and 76 of Energia's 101 example sketches build (SWEEPS.md). Questions and errors: [FAQ.md](FAQ.md).

Terms: [vocab](../../docs/vocab.md) (DriverLib, F3 SDK, SysConfig, NVS, CCFG, OpenOCD, XDS110 and UART backchannel are there). **IOMUX** is the chip's pin multiplexer. Earlier layers this builds on: [portability/arduino](../../portability/arduino/README.md) (a 649-line layer under Arduino_GFX, built by `build.sh`, not installable) and [the Zephyr-based core](../../portability/arduino/zephyr/README.md) (Blink and AnalogReadSerial). Board runs 2026-11-12 to 2026-11-14 on an Intel Mac (macOS 15) with Arduino CLI 1.5.1, MSPM0 SDK 2.11.00.07, F3 SDK 9.21.00.36 LTS and TI Arm Clang 5.1.1.LTS (C++17, no exceptions, no RTTI). Packaging checked 2026-12-13 on an Apple silicon Mac. 1 kB = 1,024 bytes.

## What each Arduino call does today

Status words: **bench-proven** (ran on the board, evidence in `logs/`), **builds** (compiles and links, not run or not checked on the board), **not done**. Date is the run date.

| Call | LP-MSPM0G3507 | LP-EM-CC2340R5 | How it is done |
|---|---|---|---|
| `pinMode` | bench-proven OUTPUT, 2026-11-12; input modes build | bench-proven OUTPUT, 2026-11-12; `INPUT_PULLUP` and `INPUT_PULLDOWN` failed the check on DIO14 ([FAQ](FAQ.md#on-the-cc2340r5-fail-input_pullup-and-input_pulldown-on-dio14)) | DriverLib IOMUX calls; F3 `GPIO_setConfig` |
| `digitalWrite`, `digitalRead` | the check through the jumper failed with no wire (`logs/apicheck-nowire.log:20`); the output read-back is not shown | output read-back on DIO14 passed (`logs/cc2340r5-apicheck.log:13`); the check through the jumper failed with no wire (line 39) ([FAQ](FAQ.md#fail-digitalwritedigitalread-through-the-jumper)) | GPIO output and DIN registers |
| `attachInterrupt` | builds (needs the jumper) | builds (needs the jumper) | GPIO interrupt, `RISING`, `FALLING`, `CHANGE`; `LOW` and `HIGH` stop at a breakpoint |
| `analogRead` | builds (needs the jumper) | returns a number on a floating pin (A1); value not checked | 12 bit ADC; `analogReadResolution` sets 1 to 12 bits |
| `analogWrite` | builds (needs the jumper) | builds; the duty check read 0 on four pins with no wire ([FAQ](FAQ.md#on-the-cc2340r5-analogwrite-duty-reads-0-percent)) | edge-aligned PWM on TIMG8, 7, 6, 0 and 12; 490 Hz, `analogWriteFrequency` changes it. CC2340R5: four pins (DIO14, 15, 11, 21) |
| `millis`, `micros`, `delay`, `delayMicroseconds` | bench-proven, 2026-11-12: `delay(100)` took 100,005 µs, `delayMicroseconds(500)` 503 µs | bench-proven, 2026-11-12: `delay(100)` 100,001 to 100,002 µs, `delayMicroseconds(500)` 500 to 501 µs | SysTick 1 ms and counter |
| `Serial` | bench-proven, 2026-11-12: banner and echo | bench-proven, 2026-11-12: banner; no echo of typed text in the log ([FAQ](FAQ.md#cc2340r5-serial-echo-of-typed-text-not-seen)) | UART on the XDS110 backchannel, 115200 default, interrupt receive ring |
| `Wire` | builds; no device on the bus | bench-proven bus scan, 2026-11-12 (found a device at 0x3C, not identified) | I2C controller only; target mode accepted and ignored |
| `SPI` | bench-proven, 2026-11-12: transfer, `transfer16` and buffer checks through the chip's internal loopback | same result, 2026-11-12 | SPI controller; chip select is the sketch's pin |
| EEPROM (`EEPROM.h`) | bench-proven, 2026-11-12: boot counter read 10, write 1.79 ms | bench-proven, 2026-11-12: write 5.19 ms | MSPM0: the last flash sector. CC2340R5: one 2 kB NVS sector. Every changed write erases and rewrites the sector, so use it for settings |
| `Servo` (package copy) | bench-proven pulse, 2026-11-12: 1,472 µs for 90 degrees (1,472 expected), measured on the pin's own output; no servo was wired | builds; the pulse check read 0 µs ([FAQ](FAQ.md#on-the-cc2340r5-fail-servo-90-degrees-pulse-0-us-1472-expected)) | any pin, 8 servos, timer interrupt (MSPM0). CC2340R5: the four PWM pins |

The CC2340R5 self-test restarted twice before it finished (`ApiCheck start` three times in `logs/cc2340r5-apicheck.log`); read the last pass only ([FAQ](FAQ.md#the-cc2340r5-self-test-restarts-and-prints-apicheck-start-again)).

## The proof sketches

Each one is a sketch in `examples/`, `cc23x0/examples/` or a test folder. TI's nearest example is named where one exists; none of TI's examples has an Arduino API.

| Proof | Result | Nearest TI example |
|---|---|---|
| Blink (`examples/Blink`) | G3507: LED1 (PA0) half periods 986 to 991 ms over 6 s, read through the debugger ([FAQ](FAQ.md#the-g3507-blink-half-period-reads-991-ms-not-1000)). CC2340R5: the LED pin seen high and low in 4 samples, not timed | `gpio_toggle_output` (MSPM0 SDK, nortos driverlib); F3 `drivers/empty` |
| Serial echo (`examples/SerialEcho`) | G3507: banner and the echoed line `hello fox red`. CC2340R5: banner only (table above) | `uart_echo_interrupts_standby`; F3 `drivers/uart2echo` |
| Servo (`examples/ServoSweep`) | The pulse is bench-proven (table above); the sketch's compile status and the servo itself are not logged | none |
| I2C and SPI devices (`examples/Opt3001Light`, `examples/OledText`, `examples/SharpDisplay`) | Not run: they need an OPT3001 BoosterPack, an SSD1306 OLED and a BOOSTXL-SHARP128. Compile status of these three sketches is not logged. The Adafruit SSD1306 library example compiles in the sweep. The HDC2010 library did not compile ([FAQ](FAQ.md#the-hdc2010-library-does-not-compile)) | `i2c_controller_rw_multibyte_fifo_poll`; `spi_controller_*`; F3 `drivers/i2ccontroller`. None reads these parts |
| NeoPixel ring (`examples/NeoPixelRing`) | G3507: `show()` runs and was timed, 3 percent longer than designed; the waveform is not checked on a pin and no ring is connected ([FAQ](FAQ.md#does-neopixel-work-on-the-g3507)) | none |

How NeoPixel works: Adafruit_NeoPixel 1.15.5 is unmodified. Its only hook for a core it does not know is an external `psoc6_show()`, which `neopixel.cpp` provides (`Arduino.h` defines `ARDUINO_ARCH_PSOC6`). The CPU writes three 14-cycle slots per LED bit to the pin's GPIO set and clear registers, on any pin.

The stock Servo library (1.3.0) has one timer file per architecture and stops with `#error "This library only supports boards with an AVR, SAM, SAMD, NRF52, STM32F4, Renesas, XMC, ESP32 or Zephyr core."`, the text from its `Servo.h` ([FAQ](FAQ.md#the-stock-servo-library-stops-with-error-on-a-new-core)). This package ships its own `Servo` with the same class.

## Library coverage additions (2026-12-19)

Added so more popular libraries compile. Everything here compiles and links; **none of it has run on a board** (see the list below). Each name and signature follows the official ArduinoCore-API and arduino-pico, ArduinoCore-samd or the ESP32 core. The code is written here; no LGPL or GPL core code was copied. `api/` is still ArduinoCore-API 1.5.2 unmodified.

| Added | Boards | Matches |
|---|---|---|
| `pins_arduino.h` in the variant folder (`variant.h` now includes it); `A0`.., `SS`, `MOSI`, `MISO`, `SCK`, `SDA`, `SCL` as `static const uint8_t` in C++; `SERIAL_PORT_MONITOR`, `SERIAL_PORT_HARDWARE`; `HAVE_HWSERIALn` | both | arduino-pico, ArduinoCore-samd |
| `NOT_AN_INTERRUPT`, `digitalPinToInterrupt()`, `portModeRegister()`, `attachInterrupt(pin, fn, int mode)` | both | ArduinoCore-API, arduino-pico |
| `pgmspace.h`, `vsnprintf_P`, `printf_P`, `FPSTR`; `strlcpy`, `strlcat`, `strtok_r`, `strsep`, `strcasecmp`, `usleep`, `sleep`, `fcntl.h`, `unistd.h`, `sys/time.h` | both | arduino-pico, newlib |
| `gettimeofday`, `settimeofday`, `time`, `clock`, `gmtime_r`, `localtime_r` (time since boot until set; no zone database) | both | newlib |
| `Serial.printf`, `write(int)` and `write(long)` overloads on `Serial` and `Wire` | both | ESP32, arduino-pico |
| `Wire.requestFrom(addr, n[, stop])`, the 5-argument register form, `Wire.begin(sda, scl[, hz])`, `setSDA`, `setSCL` (true only for the port's fixed pins) | both | ArduinoCore-samd, arduino-pico |
| `Serial1`, `Serial2`, `Serial3` | MSPM0 only | Serial1 existed; Serial2 on PB17 (TX) and PB18 (RX), Serial3 on PB12 (TX) and PB13 (RX), from the board's SysConfig header map |
| `SoftwareSerial` (own implementation) | both | AVR SoftwareSerial API |
| `tone()`, `noTone()` | CC2340R5 (MSPM0 already had them); the four PWM pins, 46 Hz to 100 kHz | Arduino reference |
| `compiler.libraries.ldflags` in the link recipe, so a library with a `ldflags=` property links | both | arduino-cli |

**SoftwareSerial limits:** 8N1 only, 1,200 to 57,600 baud (designed for 9,600 to 38,400), one listening instance at a time, a bad stop bit drops the byte. TX runs with interrupts off for the whole byte; RX samples in the pin interrupt at mid-bit. MSPM0 keeps `millis()` correct during this by counting SysTick wraps; the CC2340R5 uses its 1 us timer.

**Left out on purpose:**
- CC2340R5 `Serial1`, `Serial2`, `Serial3`. SysConfig offers a second UART only on DIO12, 15, 16, 20 and 22 for RX, and each is already used (SPI MISO, the green LED and a PWM pin, the debug port, the backchannel). Evidence: `logs/cc2340r5-second-uart-sysconfig-2026-12-19.txt`. Libraries that need `Serial1` fail there with "undeclared identifier".
- `ISR()` and other AVR register macros, WiFi, Ethernet, BLE (`ArduinoBLE` needs a board HCI transport), USB device classes, `wiring_private.h` (SAMD-only), Wire1.
- `IPAddress(0ul)` in the PubSubClient and Ethernet family is ambiguous because `uint32_t` is `unsigned int` on this toolchain; the fix belongs in ArduinoCore-API.
- No fake `ARDUINO_ARCH_AVR` or `ARDUINO_ARCH_ESP32` was defined. The two vendor macros that were already here (`STM32F1xx` for IRremote and `ARDUINO_ARCH_PSOC6` for NeoPixel) stay; `STM32F1xx` sends FastLED and four libraries built on it into FastLED's "Unknown STM32 core" `#error`. The lab's own `ports/fastled` is the real fix.

**Two libraries regressed after these additions and are fixed (2026-12-20, compile only).** LiquidCrystal I2C 1.1.2 (its CustomChars example has a variable named `clock`): `Arduino.h` pulled in TI's `<time.h>`, which declares `clock()`. `Arduino.h` no longer includes `<time.h>`, as on AVR; `gmtime_r` and `localtime_r` are declared by the core's own `time.h`, which wraps TI's. bb_epaper 2.1.11 (its badger2040_life example calls `initIO` with four arguments): the pin names `SCK`, `MOSI` and the rest were typed constants without a macro, so the library's `#ifdef SCK` took the branch with no default pins. Each name is now also a macro for itself in `pins_arduino.h`. Both examples compile unmodified on both cores; the library sources are untouched. The full 2,000-row rerun was not repeated: the earlier 969-row rerun went from 130 to 153 passes on the MSPM0 core and from 124 to 145 on the CC2340R5 core, before these two fixes. Log: `logs/libfix-2026-12-20.txt`.

### Needs a board run

Nothing in this section has run. Observe, then change the word "builds" to "bench-proven" with the log in `logs/`.

| Board and wiring | Run | Expect |
|---|---|---|
| MSPM0, no wire | `tests/ApiCheck`, read the compat lines | every `compat:` line PASS; SoftwareSerial 9,600 baud byte time 1,030 to 1,060 us; a request for 115200 refused |
| MSPM0, no wire (chip's internal UART loopback) | the Serial1, Serial2 and Serial3 lines of ApiCheck | each loopback line PASS |
| MSPM0, USB-serial adapter | send from `Serial2` and `Serial3` | text arrives from header pins 18 (TX) and 19 (TX); RX on pins 25 and 35 receives |
| MSPM0, jumper PB16 to PA27 | the wired block | SoftwareSerial loopback at 9,600, 19,200 and 38,400; the `tone()` edge count |
| MSPM0, logic analyser on PB13 | SoftwareSerial TX | bit width 104.2 us at 9,600 baud |
| MSPM0 | `millis()` across SoftwareSerial traffic | no lost milliseconds |
| CC2340R5, no wire | ApiCheck compat lines | every line PASS |
| CC2340R5, jumper DIO11 to DIO5 | the wired block | SoftwareSerial loopback; `tone()` edge count |
| CC2340R5, scope on DIO11, 14, 15, 21 | `tone(pin, 1000)` | 1 kHz; with a duration, it stops at the next `yield()` or `delay()` |
| CC2340R5 | `portModeRegister` after `pinMode` | the pin's bit follows the mode |

Known limit: `analogWrite` after `tone()` on the CC2340R5 without `noTone()` first mixes two PWM units.

## What TI lacks

- No Arduino API on any TI SDK. Nearest pieces: DriverLib and the F3 drivers.
- MSPM0: no Arduino-style EEPROM (TI ships `eeprom_emulation_type_a` and `_b`, a different API) and no pin-to-timer map in DriverLib; the PWM table in `mspm0/variants/lp_mspm0g3507/pin_tables.h` is generated from the device header.
- CC2340R5: the pin and the peripheral are fixed at SysConfig time, so there is no run-time `pinMode` to a peripheral and PWM works on four pins; the I2C driver cannot send an address-only write, so the Wire scan probes with a one-byte read; the UART2 driver has no transmit flush, so `Serial.flush()` waits by time; no Arduino-style EEPROM (the package builds one on the NVS driver).

## Install

Two TI installs are needed on the build machine (free myTI login): the MSPM0 SDK or the F3 SDK, and TI Arm Clang (`ti-cgt-armllvm`, inside CCStudio or standalone). Their paths are `ti.sdk.path` and `compiler.path` at the top of `platform.txt`; override them in a `platform.local.txt` beside it. The package is not published, so the index is local.

Build the package archive and its index:

```bash
cd ports/arduino-core-ti && ./pack.sh
```

It prints the archive path, its size and a SHA-256, for example `out/foxredlabs-mspm0-0.1.0.tar.bz2  59334 bytes  sha256 ...` (`logs/pack-2026-12-13.txt`). For the CC2340R5, run `PLATFORM=cc23x0 ./pack.sh`; it writes `out-cc23x0/`.

Serve the index:

```bash
python3 -m http.server 8765 --directory out
```

Install the core:

```bash
arduino-cli core install foxredlabs:mspm0 --additional-urls http://127.0.0.1:8765/package_foxredlabs_index.json
```

Compile a sketch:

```bash
arduino-cli compile -b foxredlabs:mspm0:lp_mspm0g3507 examples/Blink
```

Check the whole path in one command:

```bash
tests/install/install_check.sh
```

It packs both platforms, serves the index on a free local port, installs each package into a throwaway Arduino folder (yours is not touched) and compiles Blink, SerialEcho, ApiCheck and the three bundled libraries' examples. With [arduino-lint](https://arduino.github.io/arduino-lint/latest/installation/) on `PATH`, it first lints the package index and the packed platform in strict mode. It prints one row per step and ends with `OK`; any failed step makes it exit 1. Expected on 2026-12-20 (Apple silicon Mac, Arduino CLI 1.5.1, arduino-lint 1.3.0; `logs/install-check-2026-12-20.txt`): 20 rows, all `ok`, no lint errors or warnings. Sizes from that run are in `data/results/mspm0g3507.csv` (Blink 1.5 kB of flash, ApiCheck 28.8 kB) and `data/results/cc2340r5.csv` (5.9 kB and 38.3 kB). The library examples `EepromCounter`, `Sweep` and `SoftwareSerialEcho` compile and have not run on a board. In the Boards Manager list the packages show as "Fox Red Labs MSPM0 (DriverLib)" and "Fox Red Labs CC23xx (SimpleLink F3 SDK)"; the ids `foxredlabs:mspm0` and `foxredlabs:cc23x0` are what the commands use.

### The package index, prepared and not hosted

`./release.sh` writes `dist/`: one index, `package_foxredlabs_index.json`, that lists both platforms with the archive URLs, sizes and SHA-256 checksums, the two archives, and `SHA256SUMS`. The URLs point at `https://foxredlabs.dev/arduino/`, where nothing is served today, so the Boards Manager line below does not work yet. `./release.sh --verify` proves the same files install: it serves them on `127.0.0.1` with the URLs pointed there, lints the index, installs both platforms into a throwaway Arduino folder and compiles Blink on each (2026-12-20: lint clean, both installed, 1,504 B and 6,076 B).

Once the three files in `dist/` are served at that address, the install is one line in the Arduino IDE (Settings, Additional boards manager URLs) or the CLI:

```
https://foxredlabs.dev/arduino/package_foxredlabs_index.json
```

The index lists no tools, so the TI SDK and TI Arm Clang stay a manual install. Why, from the licence files in the installs (read 2026-12-20; not legal advice):

| Piece | What its licence says | In the index |
|---|---|---|
| MSPM0 SDK 2.11.00.07: DriverLib, device files, CMSIS Core | BSD-3-Clause and Apache-2.0, "Source and Binary" (`manifest_mspm0_sdk_2_11_00_07.html`); TI publishes the same parts at [github.com/TexasInstruments/mspm0-sdk](https://github.com/TexasInstruments/mspm0-sdk) | Could be packed as a tool archive with its notices. Left out while the compiler is manual |
| SimpleLink Low Power F3 SDK 9.21.00.36 LTS | "TI Text File License", "Binary and limited source"; redistribution is "for use only with TI Devices", with notices and the licence kept (`license_simplelink_lowpower_f3_sdk_9_21_00_36_LTS.txt`). It does not say who may host a copy | Not included |
| TI Arm Clang 5.1.1.LTS | The compiler binary is under a "TI Text File" licence whose text is not in the install, and the installer shows a click-through licence (`TI_Arm_Clang_Compiler_5.1.1_manifest.html`) | Not included; hosting or fetching it needs TI's written permission |

A new version: raise `version=` in the platform's `platform.txt`, run `./release.sh --verify`, and commit `dist/`. An archive that has been served is never replaced under the same version number, because the CLI checks the checksum.

Upload to the G3507 goes through OpenOCD (`upload.openocd.*` properties in `platform.txt`); the runs here flashed with `tools/frl/frl.py flash` instead. Back up first: `frl flash` on the CC2340R5 erases the whole chip, including its boot configuration (CCFG), and the backup puts both back ([FAQ](FAQ.md#frl-flash-on-the-cc2340r5-erases-the-whole-chip)).

## Build notes

- Add `-x c++` to the cpp flags, because `tiarmclang` did not preprocess `Sketch.ino.cpp.merged`. Set in `platform.txt`.
- Define `HOST` so ArduinoCore-API does not declare `atexit`, which TI's `stdlib.h` rejects, and link with `-Wl,-u,main`, so the boot code finds `main`. Both are set in `platform.txt`; the first errors were not saved.
- Write a function that holds a `static` local on several lines. A one-line version confused Arduino CLI's prototype generator (seen, not saved).
- A one-shot MSPM0 timer re-armed from its own load event either stalls or storms; the Servo library uses a free-running timer and a compare interrupt. [FAQ](FAQ.md#the-one-shot-mspm0-timer-stalls-or-storms).

## Not run yet

- G3507 checks that need a jumper from J2 pin 11 (PB16) to J1 pin 8 (PA27): `digitalWrite` and `digitalRead` through the jumper, `attachInterrupt`, `analogWrite` and `analogRead`. The wiring picture for the other parts is [arduino-core-g3507.svg](../../site/media/wiring/arduino-core-g3507.svg).
- CC2340R5: the same checks need header pin 18 (DIO11) wired to header pin 27 (DIO5).
- Causes not found: the `INPUT_PULLUP` and `analogWrite` failures and the self-test restarts on the CC2340R5 (FAQ entries above).

## Next step

Fit the jumper on the LP-MSPM0G3507 and run the self-test again: flash `tests/ApiCheck` and read the serial port. The checks that print `SKIP interrupt, PWM and analogRead checks: jumper PB16 to PA27 not present` in `logs/apicheck-nowire.log` should then run. The files: `mspm0/` and `cc23x0/` are the two platforms (boards.txt, platform.txt, cores, variants, libraries); `pack.sh` builds the archive and index; `bench/` holds the flash, serial and pin-timing scripts.
