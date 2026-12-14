<!-- experiment
id: E321
board: LP-EM-CC2340R5
date: 2026-11-10
status: waiting
reached: run
line: ESPHome's `i2c:` bus, a new `ti_adc` sensor and a new `ti_pwm` output build on TI's I2C, ADC and PWM drivers on the cc27xx and cc23xx platforms. Only PWM is verified, on the LP-EM-CC2755P10: a 1 kHz timer period of 47,999 counts held compare values of 11,999 and 35,999 for 25 percent and 75 percent (observed 2026-11-10, not saved). On the LP-EM-CC2340R5 with no sensors BoosterPack, an I2C scan reported a device at 0x3C and the HDC2080 start failed with "Communication failed"; no sensor reading was taken. The ADC on open pins read about 1 to 1.8 V, and accuracy was not tested. SPI and UART buses were not done.
stop: hardware
-->
# Can ESPHome's stock sensor and output components run on TI's I2C, ADC and PWM drivers?

**Short answer.** PWM works and was checked against the timer's registers. I2C and ADC did not get a real proof: no sensor answered and no analog reading was compared with a known voltage. `ti_pwm` drives an LGPT timer through TI's PWM driver for `output:` and `light: monochromatic`, and the timer's compare register showed the right duty. For I2C, ESPHome's `i2c:` and `hdc2080` configuration builds, but with no sensors BoosterPack the scan reported 0x3C and the HDC2080 start failed with "Communication failed". `ti_adc` read open pins at about 1 to 1.8 V; that is all that was seen. ESPHome's `adc`, `zephyr_pwm` and `i2c` code is built for nRF devicetree, so `ti_adc` and `ti_pwm` are new components and `i2c:` reuses ESPHome's class with a TI driver underneath. The board FAQs have the matching entries: [CC2340R5](../../cc2340r5/FAQ.md) and [CC2755P10](../../cc2755p10/FAQ.md).

Terms: [vocab](../vocab.md). PWM is pulse-width modulation. LGPT is the chip's general-purpose timer. DIO is a digital input/output pin of the chip (DIO16 is pin number 16 in TI's naming). SysConfig is TI's tool that generates the driver setup code for pins and peripherals. DSLite is TI's command-line debug and flash tool, used here to read the timer registers. The sensors BoosterPack is BP-BASSENSORSMKII.

**Question.** Do `i2c:`, an analog input and a PWM output work from an ESPHome YAML on the TI platforms, with ESPHome's own components on top?

**What was expected.** TI's drivers are configured by SysConfig, so each bus and pin has to be a SysConfig instance generated from the YAML. With the BoosterPack on the LP-EM-CC2340R5 (no wires), the HDC2080 at 0x40 and the OPT3001 at 0x44 should answer on DIO0 and DIO24 (the header's I2C pins). A pin tied to 3V3 should read near 3.3 V. ESPHome's `i2c`, `spi` and `uart` components are limited to a list of platforms, so the platform has to let its names through.

**What was tried.**

1. `periph.py` turns `i2c:`, `ti_adc` and `ti_pwm` entries into SysConfig instances with the pins from the YAML, checked against the pin table (a signal the pin cannot carry is refused), and writes a header the shim reads.
2. `shim/i2c_bus_f3.cpp` implements ESPHome's `ZephyrI2CBus` class on `I2C_transfer`; `shim/ti_periph.cpp` has the ADC and PWM calls the two components use.
3. PWM on the LP-EM-CC2755P10 red LED (DIO16, LGPT3; the CC2340R5's red LED is DIO14, a different board): light cycled between 25 percent and 75 percent with gamma off, the timer registers read with DSLite. Observed 2026-11-10, not saved.
4. I2C on the LP-EM-CC2340R5 with nothing plugged on, then ADC on the LP-EM-CC2755P10 with DIO21 and DIO22 open. Both observed 2026-11-10, not saved.
5. SPI and UART buses: ESPHome's schemas for both name their platforms in the schema itself and the generated code needs a platform class; not attempted past reading them.

**How far it got.** PWM verified on the CC2755P10. I2C and ADC built and ran, but with no connected part they proved nothing about reading a sensor or a voltage.

| Step | Result | Cause tag | What fixed it |
|---|---|---|---|
| `i2c:` in the YAML | `This feature is only available on [esp32, esp8266, rp2, nrf52, host]` | Third-party behavior | The platform wraps ESPHome's platform gate so its names pass wherever nrf52 does |
| `spi:` | The same message, and the list has no nrf52 | Third-party behavior | Not fixed: the generated code needs an SPI class for the platform |
| SysConfig, ADC pin | `DIO21` is not a pin name on the CC2755P10 | Our mistake | Use the name with its analog suffix, `DIO21_A4` |
| SysConfig, PWM on the CC2755P10 red LED pin (DIO16) | Resource conflict with TI's red LED GPIO instance | Tool or docs | Drop that instance when a driver takes the pin; keep its macro as the DIO number |
| Compile, `light` | `static assertion failed: std::numeric_limits<float>::is_iec559` | Third-party behavior | TI's C++ library reports false for IEEE float; the assertion is removed in the build copy |
| PWM, CC2755P10, DIO16 | Period 0xBB7F (47,999), compare 0x2EDF at 25 percent and 0x8C9F at 75 percent, matching 11,999 and 35,999 (observed 2026-11-10, not saved) | | |
| I2C scan, CC2340R5, no BoosterPack | Scan reports one device at 0x3C; the HDC2080 start fails with "Communication failed" (observed 2026-11-10, not saved) | Unknown (suspected: Setup or handling) | Nothing fixed. Suspected: the scan's zero-length address probe is a one-byte write and a bus with no pull-ups floats, so 0x3C may be a false hit. Not tested with the BoosterPack |
| ADC, CC2755P10, open pins | About 1 to 1.8 V from DIO21 and DIO22, drifting (observed 2026-11-10, not saved) | Unknown (suspected: Setup or handling) | Nothing fixed. Suspected: floating inputs, which is unproven; a jumper to 3V3 and to GND is the test, and ADC accuracy was not tested |

**What this does not establish.** No humidity, light or voltage reading checked against anything; ADC accuracy was not tested and the floating-input cause is a guess. The 0x3C hit is not shown to be a real device. The I2C probe for a bus scan may report false devices on a bus with no pull-ups. One PWM output per timer, so at most as many as the chip has LGPT timers. No SPI and no UART bus.

**Ask.** Can ESPHome's bus components declare their platform support through a hook, not through `only_on` lists in each schema?

**Effort.** No timestamp was saved, so no duration is claimed. The I2C and ADC proofs wait for the bench step.

**Verdict.** Partly done. Worked: the YAML builds into all three drivers, and PWM duty matched the timer registers. Did not work or not shown: the HDC2080 start failed, no sensor reading or voltage was checked, and SPI and UART were not done.
