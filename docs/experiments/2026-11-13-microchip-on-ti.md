<!-- experiment
id: E337
board: LP-MSPM0G3507
date: 2026-11-13
status: in progress
reached: link
line: 25 of 25 popular Arduino libraries compile on the LP-MSPM0G3507 (24 on 2026-11-13; FastLED joined on 2026-12-04 through a platform layer; 5 are built from our own small sketches); NeoPixel show() runs on the board but its waveform and a ring are not checked; Melody and Harmony have name tables and no shim
stop: A ring on PB8 and a scope or logic analyzer for the NeoPixel waveform
-->
# Does Microchip-era code (Arduino libraries, MCC Melody and Harmony drivers) run on a TI LP-MSPM0G3507?

**Short answer.** All 25 Arduino libraries build; Microchip's generated drivers are a lookup table only. Of 25 widely used Arduino libraries, all 25 compile and link against the LP-MSPM0G3507 board package. History: 22 before this work, 24 on 2026-11-13, 25 once FastLED got a platform layer on 2026-12-04 ([ports/fastled/README.md](../../ports/fastled/README.md)). Five libraries (Adafruit GFX, PubSubClient, Servo, U8g2, Unified Sensor) are built from our own small sketches in `tests/libsweep/`; the rest use their stock examples. 23 of 25 compile on the LP-EM-CC2340R5 package. We timed Adafruit NeoPixel's `show()` on the G3507 with the chip's own cycle counter (SysTick); nobody has looked at the pin. For Melody and Harmony there is no shim: the table in [docs/porting/microchip.md](../porting/microchip.md) lists each Microchip call with a TI call beside it, and no call has been run except rows that point at the existing STM32 layer (`stm32-hal-shim`).

The table below is the 2026-11-13 state; its FastLED row was fixed on 2026-12-04.

Terms: [vocab](../vocab.md). A shim is a thin layer that maps one vendor's calls onto another's; a platform layer is the same idea inside one library. An idiom is one way of using a call, such as one UART write. Melody is Microchip's code generator (MCC) for PIC and AVR chips, Harmony its framework for SAM and PIC32 chips. A core is the board package that makes Arduino calls work on a chip. SysTick is the Arm chip's built-in cycle counter. PB8 and PB4 are two GPIO pins of the G3507. CTL0 is the SPI control register. Built on an Intel Mac, Arduino CLI 1.5.1, MSPM0 SDK 2.11.00.07, F3 SDK 9.21.00.36 LTS, TI Arm Clang 5.1.1.LTS. Builds of 2026-11-13.

**Question.** Can Microchip's two reuse routes, AVR-era Arduino libraries and MCC Melody or Harmony drivers, land on MSPM0 through the existing Arduino core and the porting tables?

**Vendor position.** As of 2026-11-13 (checked on TI's MSPM0 and CC23xx software pages; no link saved) TI ships no Arduino core for either chip and no Microchip migration kit for these two routes; the nearest TI tool is the CCStudio migration skill for non-TI projects. Microchip documents the Melody and Harmony call names (MCC Melody API Reference; the `csp` peripheral library headers), which is what the tables use.

**What was tried.**
1. NeoPixel. The library has one hook for a core it does not know, an external `psoc6_show()`; the core supplies it with a three-slot waveform per LED bit (the 110 and 100 patterns of `hl_ws2812.c`), timed in core cycles. A host test checks the byte encoder against that encoder on 2,000 random frames (`ports/arduino-core-ti/tests/neopixel/encode_test.c`): no mismatch; that run's output was not saved, so treat it as unverified until it is rerun. `strandtest` builds unchanged.
2. A sweep of 25 libraries (`ports/arduino-core-ti/tests/libsweep/`).
3. `data/porting/apis/mcc-melody.json` and `harmony.json`, rendered to `docs/porting/microchip.md`.

**How far it got.** Library sweep, per library, in [the core README](../../ports/arduino-core-ti/README.md#library-sweep). NeoPixel on the board (a 20-pixel test; the FastLED page uses a 24-pixel ring): 20 pixels in 20.8k core cycles (the minimum of 7 runs; the log holds one run) against 20,160 designed, about 3 percent long, on PB8 and PB4 alike (`ports/arduino-core-ti/logs/g3507-neopixel-timing.log`, `data/results/mspm0g3507.csv`). Problems and fixes are also in [the core FAQ](../../ports/arduino-core-ti/FAQ.md).

| Check | Result | Cause tag | What fixed it |
|---|---|---|---|
| PubSubClient | `use of undeclared identifier 'strnlen'` | Tool or docs | TI's libc does not declare it; the core declares and defines it |
| IRremote | `no timer code for this CPU` (shortened in the log; `logs/libsweep-mspm0-before.txt` line 14 has the full line) | Our mistake | its STM32 branch uses a `HardwareTimer` class; the core supplies one on TIMA0 and defines `STM32F1xx` |
| FastLED | platform not recognized, then `Unknown STM32 core - cannot configure LED system definitions` | Third-party behavior | fixed 2026-12-04 with a platform layer (it had no timing path for this chip family on 2026-11-13) |
| Sweep examples | the Unified Sensor and U8g2 examples need another library or a hand-picked constructor | Our mistake | small sketches that use the library alone |
| SPI frames | three readings for a 60-byte transfer: 809 us (CTL0 0x1F), 424 us (0x0F, 16-bit frames), 809 us (0x1F); 8-bit frames should take 210 us, so the frame size changed from run to run | Our mistake | the SPI configuration struct was uninitialized; now zeroed. The fixed core was not re-timed |
| SPI-fed NeoPixel | SPI1 spends 133 cycles per byte against 112 for the bits | Unknown (suspected: a frame gap in the controller) | left off (`NEO_USE_SPI`); the timed-GPIO path is the default |
| NeoPixel `show()` on the board | 20 pixels in 20.8k core cycles, 3 percent over the 20,160 designed; the pin was not watched | Unknown | wire the ring and look at PB8 with a logic analyzer |
| `holiday-lights` SPI timing | the board README gives 0.375 us per SPI bit at the default setting, unmeasured; the per-byte gap above is a reason to check it before first light | Unknown | open |

**Melody and Harmony.** 20 Melody calls (19 idioms; one idiom has two calls) and 19 Harmony calls are mapped, read from Microchip's headers; only rows with an existing MSPM0 proof show a TI run.

**The line.** Builds: 25 libraries. Ran on the board: NeoPixel `show()` timing and the SPI frame-size check. Not run: tone, pulseIn, the IRremote timer, every library's own device. The ring is not wired; a scope has not seen the pin.

**Next moves.** Wire the ring on PB8 and flash `examples/NeoPixelRing`; look at PB8 with a logic analyzer before trusting the waveform slots (14 core cycles each); check the holiday-lights SPI gap; pick one open-source Melody project with UART and I2C and prove a shim; FastLED is done (2026-12-04).

**Limits.** One board; the NeoPixel figure is the minimum of 7 runs, the SPI check one capture of three readings; build-only for the sweep; versions as listed in `tests/libsweep/libs.txt`; Arduino publishes no download counts, so "popular" is stars, the 2019 top ten and the families named. The CC2340R5 package was built, not flashed.
