<!-- experiment
id: E334
board: LP-MSPM0G3507
date: 2026-11-12
status: in progress
reached: run
line: Calls that need a wire or a part (pin interrupt, PWM, analog read, I2C and SPI devices) only build; Adafruit_NeoPixel compiles and does nothing
stop: Wiring for the jumper, servo, OLED and Sharp panel
-->
# Can an Arduino board package on TI's own drivers run ordinary Arduino libraries on the LP-MSPM0G3507 and LP-EM-CC2340R5?

**Short answer.** Partly. Two board packages install with `arduino-cli` and compile every proof sketch. On the LP-MSPM0G3507 Blink, Serial, SPI through the chip's loopback, flash EEPROM, the time calls and a Servo pulse ran; on the LP-EM-CC2340R5 Blink, Serial, SPI loopback, an I2C scan, EEPROM and the time calls ran. PWM, analog read, pin interrupts and the I2C and SPI devices only build until they are wired. The per-call table is in [ports/arduino-core-ti/README.md](../../ports/arduino-core-ti/README.md).

Terms: [vocab](../vocab.md). Built on an Intel Mac, Arduino CLI 1.5.1, MSPM0 SDK 2.11.00.07, F3 SDK 9.21.00.36 LTS, TI Arm Clang 5.1.1.LTS.

**Question.** Can Arduino's core API sit on DriverLib and the F3 drivers, installed as a normal board package, so that unmodified libraries compile and run?

**Vendor position.** TI ships no Arduino core for either chip. Its nearest examples are `gpio_toggle_output`, `uart_echo_interrupts_standby`, `i2c_controller_rw_multibyte_fifo_poll`, `spi_controller_*`, `adc12_single_conversion`, `timx_timer_mode_pwm_edge_sleep`, `flashctl_multiple_size_write` and `eeprom_emulation_type_a` on the MSPM0 side, and `drivers/uart2echo`, `i2ccontroller`, `nvsinternal`, `gpiointerrupt` and `pwmled1` on the F3 side (SDK trees read 2026-11-12). None has the Arduino calls. Zephyr-based Arduino cores exist ([earlier result](../../portability/arduino/zephyr/README.md)); this is the TI-driver route.

**What was tried.** ArduinoCore-API 1.5.2 unmodified under a new core, GPIO, SysTick time, ADC, timers, UART, I2C, SPI and flash on DriverLib; the same calls on the F3 drivers with a SysConfig file generated once. A package index and `platform.txt` that Arduino CLI accepts; a copy of the Servo library and an EEPROM library. Bench runs under the probe lock, with a backup first. Everything is in `ports/arduino-core-ti/`.

**How far it got.** Configure, compile, link, flash and run on both boards for the calls above. Not measured: the calls that need a jumper or a part.

| Check | Result | Cause tag | What fixed it |
|---|---|---|---|
| Arduino CLI preprocessing | The sketch was never preprocessed; no output file | Third-party behavior | `-x c++` in the cpp flags: `tiarmclang` treats `.merged` as a linker input |
| Link | `main` undefined | Third-party behavior | `-Wl,-u,main`: TI's boot code looks for it after the core archive |
| String | `itoa` and `utoa` undefined | Third-party behavior | the core supplies them; TI's libc has none |
| Serial | silent after a reset through the debugger | Unknown (suspected: Setup or handling) | read without that reset; banner caught by opening the port before the flash |
| Servo timer | one-shot timer re-armed in its own interrupt stalled, then stormed | Our mistake | free-running timer and a compare interrupt |
| digitalRead of an output | read 0 | Our mistake | input path switched on for output pins |
| Servo library | stock 1.3.0 stops with `#error` on a core it does not list | Third-party behavior | package copy with the same class |
| NeoPixel | compiles; `show()` is 90 bytes and empty | Third-party behavior | fixed 2026-11-13 through the library's `psoc6_show()` hook ([E337](2026-11-13-microchip-on-ti.md)) |
| HDC2010 library | does not compile on any core (types used before declaration) | Third-party behavior | another library |
| LP-EM-CC2340R5 self-test | restarted twice before finishing | Unknown | not found |

**The line.** Calls that need a wire: attachInterrupt, analogWrite, analogRead, the I2C and SPI devices, the servo itself. The CC2340R5 PWM works on four pins only, and `INPUT_PULLUP` failed its check. Evidence: `ports/arduino-core-ti/logs/`.

**Next moves.** Run the wiring (J2 pin 11 to J1 pin 8 and the parts on the G3507; header pin 18 to 27 on the CC2340R5); ask Adafruit to add a core-unknown `#error` to NeoPixel's ARM branch; try 48 or 80 MHz so a bit-banged NeoPixel path could be added for the library's `show()`.

**Limits.** One board of each, one run each, no publish. Blink timing on the CC2340R5 is levels only: DSLite reads take about 4 s each. The G3507 blink half period reads 991 ms (0.9 percent short; cause unknown).
