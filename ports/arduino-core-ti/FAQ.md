# Arduino on the LP-MSPM0G3507 and LP-EM-CC2340R5: questions and fixes

Errors and questions for the two Arduino board packages in [README.md](README.md) (`foxredlabs:mspm0` and `foxredlabs:cc23x0`), run on 2026-11-12 to 2026-11-14 with Arduino CLI 1.5.1 and TI Arm Clang 5.1.1.LTS. Terms: [docs/vocab.md](../../docs/vocab.md). Board-wide errors are in [mspm0g3507/FAQ.md](../../mspm0g3507/FAQ.md).

## Running on the board

### On the CC2340R5, `FAIL INPUT_PULLUP and INPUT_PULLDOWN on DIO14`

Use `INPUT` and an external resistor until this is fixed. The self-test check on DIO14 failed in all three passes of `logs/cc2340r5-apicheck.log` (line 14). It was not tried on another pin, so the cause is not narrowed down. The check is in `cc23x0/tests/ApiCheck/ApiCheck.ino`.

### The CC2340R5 self-test restarts and prints `ApiCheck start` again

Read the last pass only. `logs/cc2340r5-apicheck.log` shows `ApiCheck start` three times, so the program restarted twice before it reached `ApiCheck done`. Pass 1 stopped after line 14, just before the first `analogWrite` check; pass 2 stopped after line 21, one `analogWrite` pin further. Only pass 3 got past them. Each restart came at an `analogWrite` check, which also read 0 on every pin, so the two may share a cause. No fault register was read. The numbers in the README come from the last pass.

### On the CC2340R5, `analogWrite` duty reads 0 percent

The check `FAIL analogWrite duty DIO14: 0 0 0 0 percent high at 0, 64, 192, 255` (and the same for DIO15, DIO11 and DIO21) read 0 at every duty. The run had no wire on the pins, and PWM on this core is on four pins only (DIO14, 15, 11, 21). Whether the pin changes with a scope or a jumper on it was not tried. `logs/cc2340r5-apicheck.log` lines 21 and 28 to 31.

### On the CC2340R5, `FAIL Servo 90 degrees pulse 0 us, 1472 expected`

The Servo pulse reads 0 us on the CC2340R5 and 1,472 us on the LP-MSPM0G3507. The CC2340R5 check reads the pin's own output with no servo wired, and the PWM duty check on the same pins also read 0. The G3507 passes the same check with no servo wired, so the missing wire does not explain the zero. Cause not found. `logs/cc2340r5-apicheck.log` line 32 and `logs/apicheck-nowire.log` line 26.

### `FAIL digitalWrite/digitalRead through the jumper`

Wire J2 pin 11 (PB16) to J1 pin 8 (PA27) on the G3507, or header pin 18 (DIO11) to header pin 27 (DIO5) on the CC2340R5, and run again. That check needs the jumper and the runs had none, so the likely cause is the missing wire, but no run with the jumper fitted has confirmed it; the log says `SKIP interrupt, PWM and analogRead checks: jumper PB16 to PA27 not present`. The interrupt, PWM and analog read checks wait for the same wire. `logs/apicheck-nowire.log` lines 20 and 21, `logs/cc2340r5-apicheck.log` lines 39 and 40.

### Is `digitalRead` of an output pin proven?

On the CC2340R5, yes: `PASS digitalWrite/digitalRead read-back on DIO14`. On the G3507 the read-back was seen on 2026-11-12. The mistake was not saving that G3507 log, so the G3507 result rests on no record. `logs/cc2340r5-apicheck.log` line 13.

### The G3507 Blink half period reads 991 ms, not 1,000

The LED is 0.9 percent fast. `logs/blink.log` shows half periods of 986 and then 991 ms over 6 s, read through the debugger. The suspects are the 32 MHz internal oscillator (no crystal behind it) and the debugger's clock. Neither was measured.

### Is the `Servo` pulse proven?

On the G3507, the pulse is: 1,472 us for 90 degrees, 1,472 expected, measured on the pin's own output with no servo wired. No servo was wired, so no motor has moved yet. `logs/apicheck-nowire.log` line 26.

### Does NeoPixel work on the G3507?

`show()` runs, but the waveform has not been checked on a pin, and no ring was connected for the run. `show()` was timed on the board; what the pin puts out was not checked. The design is 42 cycles per LED bit, 1.31 us at 32 MHz, 20.2k cycles for 20 pixels (480 bits). On the board `show()` took 20.8k cycles on PB8 (20,763 in the log, 20,762 on PB4), about 43.3 cycles or 1.35 us per bit, 3 percent long. `data/results/mspm0g3507.csv` holds 20,762, the minimum of 7 runs; the log holds one run. No scope was used. `logs/g3507-neopixel-timing.log`. Whether a WS2812 ring accepts the 3 percent longer bit is not tried.

### The one-shot MSPM0 timer stalls or storms

Use a free-running timer and a compare interrupt, as the Servo library does. Re-arming a one-shot timer from its own load event either stopped (stall) or fired without end (storm). The cause was not found and no log was saved.

### Energia builds 76 of 101 sketches

Energia's 101 built-in examples were compiled unmodified on the MSPM0 core (2026-11-14, build only). The failures are libraries and RTOS features Energia's examples expect that this core does not have. 58 of 60 in the Arduino ladder build: `MIDI` has no sketch file of that name in Energia itself, and `rekam1` needs `WiFi.h`. 16 of 26 in the Educational BoosterPack MKII group build; the rest need the LCD, OPT3001 and TMP006 libraries Energia bundled, which this package lacks. 2 of 15 MultiTasking sketches build; the rest use Energia's TI-RTOS task, event and semaphore classes, and this core has no RTOS. `Serial1` builds and has not sent a byte on a pin (nothing wired to J1 pins 3 and 4). Per-sketch results are in `tests/energia-sweep/results-package.tsv`.

### CC2340R5 Serial: echo of typed text not seen

The log shows the banner and no echo. `logs/cc2340r5-serial-echo.log` holds `echo ready` three times, the first after a garbage byte, and nothing typed back, so the echo is not proven on the CC2340R5. Three banners look like the self-test's restarts ([FAQ](#the-cc2340r5-self-test-restarts-and-prints-apicheck-start-again)), but an idle terminal would look the same: whether anything was typed during the capture is not recorded. On the G3507 the echoed line `hello fox red` was seen.

### Which two libraries fail on the CC2340R5?

23 of 25 compile; IRremote and FastLED fail (`data/results/cc2340r5.csv`, `logs/libsweep-cc23x0.txt`). IRremote: It needs a `HardwareTimer` class that our CC2340R5 core could supply and does not. FastLED: It needs a timing path for the chip inside FastLED itself, which no core can supply on its own; the 2026-12-04 platform layer in `ports/fastled/` adds one for the G3507. Details in the two Build errors entries below. The MSPM0 core passed 24 of 25 on 2026-11-13 (only FastLED failed); with the 2026-12-04 FastLED platform layer it is 25 of 25.

### tone, pulseIn and the SPI NeoPixel path: compiled, not run

These were built and not run on a board. `tone` and `noTone` (TIMA0) and `pulseIn` need a pin or a signal this bench did not wire. The SPI-fed NeoPixel output (`NEO_USE_SPI`, PB8) is in the file and switched off, because SPI1 spends 133 cycles per byte against 112 for the bits. Nothing here is run on a pin.

## Build errors

### The stock Servo library stops with `#error "This library only supports boards with an AVR, SAM, SAMD, NRF52, STM32F4, Renesas, XMC, ESP32 or Zephyr core."`

Use the `Servo` the package ships. Servo 1.3.0 has one timer file per architecture and none for a new core. The package copy has the same class.

### The HDC2010 library does not compile

Use another humidity part or write the I2C reads by hand. Its header uses types before declaring them, on every core tried. Observed 2026-11-13, not saved.

### Which Arduino libraries needed our own sketch in the sweep, and why?

Unified Sensor and U8g2 examples need another library or a hand-picked constructor, so the sweep uses small sketches in `tests/libsweep/` that use the library alone (GFX, PubSubClient, Servo, U8g2, Unified Sensor).

### Is the SPI speed in the `holiday-lights` README (0.375 us per bit) measured?

No. It is the default setting, unmeasured. SPI1 spent 133 cycles per byte against 112 for the bits on the G3507, so check the gap before first light.

### IRremote fails with `no timer code for this CPU` on the MSPM0 core

The MSPM0 core now supplies a `HardwareTimer` on TIMA0 and defines `STM32F1xx`, which fixes it. Seen in `logs/libsweep-mspm0-before.txt` line 14; the receive interrupt was not run on a board.

### What is the TI call for Microchip's `UART1_Write` (MCC Melody) or a Harmony call?

Look it up in [docs/porting/microchip.md](../../docs/porting/microchip.md): 20 Melody and 19 Harmony calls are mapped to TI calls from Microchip's headers. There is no shim, and only rows that point at the STM32 layer have a TI run. Experiment E337.

### Does an Arduino sketch that uses `avr/io.h` build on the LP-MSPM0G3507?

Not tested. The 25-library sweep only covers libraries that use the Arduino API.

### IRremote fails to build on the CC2340R5

Use the MSPM0 package, or add a timer wrapper to the CC2340R5 core. IRremote 4.7.1's STM32 branch needs a `HardwareTimer` class, and the MSPM0 core provides one (TIMA0, 50 us) and the CC2340R5 core does not. The receive interrupt was not run on a board. `logs/libsweep-cc23x0.txt` line 14.

### FastLED fails with `Unknown STM32 core - cannot configure LED system definitions`

Since 2026-12-04 FastLED builds and runs on the MSPM0G3507 through a platform layer (`ports/fastled/README.md`); on a core without that layer, use Adafruit NeoPixel, which works through the core's own `show()`. FastLED 3.10.9 needs a timing path per chip family for its clockless LED output. `logs/libsweep-mspm0.txt` line 15 shows this error on the MSPM0 core. On the CC2340R5 and on the original MSPM0 core the library stops earlier, at its platform check (`logs/libsweep-cc23x0.txt` line 15).

### PubSubClient fails with `use of undeclared identifier 'strnlen'`

Use the current core, which declares and defines `strnlen`. TI's libc does not declare it and PubSubClient.cpp calls it. The error is from `logs/libsweep-mspm0-before.txt` line 18, on the original core; the library passes on both current cores.

### The link ends with a missing `main`, or the compile rejects `atexit`

Define `HOST` for the core build and link with `-Wl,-u,main`. ArduinoCore-API declares `atexit` and TI's `stdlib.h` rejects it, and TI's boot code does not find `main` in the core archive unless the linker is told. Both are set in `platform.txt`. No log of the first errors was saved.

### `tiarmclang` ignores `Sketch.ino.cpp.merged`

The cpp flags need `-x c++`. `tiarmclang` ignores a file with an unknown extension under `-E`, and Arduino CLI preprocesses that file. It is set in `platform.txt`.

### Is the NeoPixel byte encoder checked?

On the host only. A host test compares the encoder against the `hl_ws2812.c` encoder on 2,000 random frames (`ports/arduino-core-ti/tests/neopixel/encode_test.c`): no mismatch. That run's output was not saved, so treat it as unverified until it is rerun.

### The SPI-fed NeoPixel path spends 133 cycles per byte, against 112 for the bits. Why?

 The SPI path is left off (`NEO_USE_SPI`); the timed-GPIO path is the default.

### Was the SPI frame-size fix re-timed?

No. The three readings for a 60-byte transfer were 809 us, 424 us (16-bit frames) and 809 us; 8-bit frames should take 210 us. (the SPI configuration struct was uninitialized; now zeroed). The fixed core was not re-timed.

### My SPI device sees 16-bit frames

Use the core as of 2026-11-13. `SPI.begin()` left the configuration struct uninitialized, stack bytes landed in CTL0, and the frame size came out wrong, changing from run to run. 60 bytes took 424 us with CTL0 0x0F (16-bit frames) once and 809 us with CTL0 0x1F twice, against 210 us expected for 8-bit frames. `logs/g3507-spi-16bit-frames-before-fix.log`.

## Flashing

### `FRL-E032 FAILED: programming did not verify` after flashing the G3507

Run `frl verify-image` with the same image. In `logs/apicheck-nowire.log` line 3 the flash step printed this, and line 6 shows `OK: the flash holds exactly ApiCheck.ino.elf`. The same happened in `logs/blink.log`, `logs/blink-flash.log` and `logs/echo-flash.log`. Details and the fix in `frl` are in [mspm0g3507/FAQ.md](../../mspm0g3507/FAQ.md) and `docs/frl-errors.md#frl-e032`.

### `frl flash` on the CC2340R5 erases the whole chip

Take the backup first, and restore after. The log says `frl: this chip's TI tools erase the whole chip before writing, including its boot configuration (CCFG); the backup frl took first puts both back`. The restore matched the backup except one sector the program on the board rewrote after it started (sector 0x7F000). `logs/cc2340r5-restore.log`.

## Mistakes to avoid

- Do not read a `FAIL` through the jumper as a broken pin: it is probably the missing wire. It was not re-run with a jumper fitted.
- Do not trust a pass of a test that needs a part you did not connect. The G3507 Servo pulse is on the pin only.
- Do not flash the CC2340R5 without a backup.
