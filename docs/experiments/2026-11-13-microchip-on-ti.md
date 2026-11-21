<!-- experiment
id: E337
board: LP-MSPM0G3507
date: 2026-11-13
status: in progress
reached: link
line: 24 of 25 popular Arduino libraries compile on the LP-MSPM0G3507 unmodified; NeoPixel show() runs on the board but its waveform and a ring are not checked; Melody and Harmony have name tables and no shim
stop: A ring on PB8 and a scope or logic analyzer for the NeoPixel waveform
-->
# Can the code people reuse from Microchip parts, Arduino libraries and MCC Melody or Harmony drivers, run on TI MSPM0?

**Short answer.** The Arduino half mostly builds. Of 25 widely used Arduino libraries, 24 compile and link unmodified against the LP-MSPM0G3507 board package (22 before this work); 23 of 25 on the LP-EM-CC2340R5 package. Adafruit NeoPixel's `show()` now runs on the G3507 and its timing is measured by SysTick, not on the pin. The generated-driver half is a table: every MCC Melody and Harmony call in the table has a TI call beside it, and none has a shim.

Terms: [vocab](../vocab.md). Built on an Intel Mac, Arduino CLI 1.5.1, MSPM0 SDK 2.11.00.07, F3 SDK 9.21.00.36 LTS, TI Arm Clang 5.1.1.LTS. Builds of 2026-11-13.

**Question.** Can Microchip's two reuse routes, AVR-era Arduino libraries and MCC Melody or Harmony drivers, land on MSPM0 through the existing Arduino core and the porting tables?

**Vendor position.** TI ships no Arduino core for either chip and no Microchip migration kit for these two routes; the nearest TI tool is the CCStudio migration skill for non-TI projects. Microchip documents the Melody and Harmony call names (MCC Melody API Reference; the `csp` peripheral library headers), which is what the tables use.

**What was tried.**
1. NeoPixel. The library has one hook for a core it does not know, an external `psoc6_show()`; the core supplies it with a three-slot waveform per LED bit (the 110 and 100 patterns of `hl_ws2812.c`), timed in core cycles. A host test checks the byte encoder against that encoder on 2,000 random frames: no mismatch. `strandtest` builds unchanged.
2. A sweep of 25 libraries (`ports/arduino-core-ti/tests/libsweep/`).
3. `data/porting/apis/mcc-melody.json` and `harmony.json`, rendered to `docs/porting/microchip.md`.

**How far it got.** Library sweep, per library, in [the core README](../../ports/arduino-core-ti/README.md#library-sweep). NeoPixel on the board: 20 pixels in 20.8k core cycles against 20.2k designed, on PB8 and PB4 alike (`ports/arduino-core-ti/logs/g3507-neopixel-timing.log`).

| Check | Result | Cause tag | What fixed it |
|---|---|---|---|
| PubSubClient | `strnlen` undeclared | Third-party behavior | the core declares and defines it (TI's libc has none) |
| IRremote | no timer code for this CPU | Third-party behavior | its STM32 branch uses a `HardwareTimer` class; the core supplies one on TIMA0 and defines `STM32F1xx` |
| FastLED | platform not recognized, then "Unknown STM32 core" | Third-party behavior | not fixed: its LED output has a timing path per chip family |
| Sweep examples | the Unified Sensor and U8g2 examples need another library or a hand-picked constructor | Our mistake | small sketches that use the library alone |
| SPI frames | CTL0 read 0x0F then 0x1F: 16-bit frames, 60 bytes took 424 us against 210 us | Our mistake | the SPI configuration struct was uninitialized; now zeroed. Every SPI device on the old core saw eight extra zero bits per byte |
| SPI-fed NeoPixel | SPI1 spends 133 cycles per byte against 112 for the bits | Unknown (suspected: a frame gap in the controller) | left off (`NEO_USE_SPI`); the timed-GPIO path is the default |
| `holiday-lights` SPI timing | the board README says 0.4375 us per SPI bit, unmeasured; the per-byte gap above is a reason to check it before first light | Unknown | open |
| Melody and Harmony names | 19 Melody and 19 Harmony idioms mapped | Our work | read from Microchip headers; only rows with an existing MSPM0 proof show a TI run |

**The line.** Builds: 24 libraries. Ran on the board: NeoPixel `show()` timing and the SPI frame-size check. Not run: tone, pulseIn, the IRremote timer, every library's own device. The ring is not wired; a scope has not seen the pin.

**Next moves.** Wire the ring on PB8 and flash `examples/NeoPixelRing`; look at PB8 with a logic analyzer before trusting the 14-cycle slots; check the holiday-lights SPI gap; pick one open-source Melody project with UART and I2C and prove a shim; find a FastLED path.

**Limits.** One board, one run, build-only for the sweep; versions as listed in `tests/libsweep/libs.txt`; Arduino publishes no download counts, so "popular" is stars, the 2019 top ten and the families named. The CC2340R5 package was built, not flashed.
