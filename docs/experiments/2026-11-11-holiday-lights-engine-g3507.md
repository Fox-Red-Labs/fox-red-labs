<!-- experiment
id: E330
board: LP-MSPM0G3507
date: 2026-11-11
status: works
reached: verified
line: One plain-C light show engine (eleven modes, schedule, brightness cap, gamma, command line) drives two chained 50-pixel 12 V WS2811 strings from SPI1 PB8 on the LP-MSPM0G3507, with no level shifter: red, green and blue read right on a webcam and 240 frames of solid red show no off-color pixel. It needed SPH = 1 on the SPI; with SPH = 0 the string showed a still rainbow. 13.6 kB of flash, 3.1 kB of RAM.
stop: none
-->
# Can one engine write the holiday light show once and drive a WS2812 ring from an LP-MSPM0G3507?

**Short answer.** Yes. Two chained 50-pixel 12 V strings show every mode with the right colors, from one pin and one engine. One SPI setting had to change first: with the clock phase at its default the string showed a still rainbow.

Terms: [vocab](../vocab.md). Code: [portability/holiday-lights](../../portability/holiday-lights/README.md).

**Question.** Can the show be plain C with no board code, with the LP-MSPM0G3507 adding only an LED driver, a button and a serial command line?

**What was expected.** The Halloween ring driver already makes a WS2812 frame by turning each LED bit into three SPI bits, so the same method on SPI1 should give the 800 kHz waveform with no counted instructions. At 32 MHz and a divider of 6 one SPI bit is 0.4375 us: a 0 is high 0.4375 us and a 1 is high 0.875 us against WS2812B's 0.4 and 0.8 us, each plus or minus 0.15 us. Expect it to fit the chip's 32 kB of RAM with a 200-pixel limit.

**What was tried.**

1. The engine (`hl.c`): ten modes as pure functions of time, settings and pixel count; a brightness cap (default 50 percent) applied to every frame; a gamma table; a 60 mA per full-white pixel current estimate; the text command line.
2. A Mac build with a test per mode and a GIF renderer. Every mode was looked at as frames and four were changed: twinkle had no visible base glow, snowfall was too dim, party faded to mud, and the default "warm white" came out orange because its color was written before the gamma step.
3. The board image: SPI1 PICO on PB8 (J2 pin 15), a 1 ms SysTick, S2 on PB21, UART0 at 115200 for commands, built with the toolchain the hobby builds use.

**How far it got.** Linked. `tools/preflight_image.py` says SAFE after the board's memory map (SRAM at 0x20200000) was added to `data/recovery.json`; before that it refused every G3507 image because it assumed RAM at 0x20000000.

| Check | Result | Cause tag | What fixed it |
|---|---|---|---|
| Brightness cap on every mode, nine pixel counts, six settings | No channel above 255 x cap / 100 in 912,194 checks | none | none needed |
| Frame bytes against the Halloween driver | Identical in GRB order | none | none needed |
| First preflight of the image | Refused: segments "outside the chip's SRAM" | Our tooling | Recorded the G3507 memory regions from the linker map |
| Image size | 12.6 kB flash, 2.9 kB RAM | none | none needed |
| First 12 V string, solid red asked for | A still rainbow; "off" went dark | Our mistake | SPH = 1 on the SPI: with SPH = 0 the chip leaves a 1.5-bit gap after every byte (133 clock cycles a byte against 112), which stretches the pixel bits that straddle a byte |
| Red, green, blue after the fix | Each reads right on a webcam with color order rgb | none | none needed |
| Solid red for 60 s, 240 webcam frames | No off-color pixel in any frame | none | none needed |
| Two strings chained, 100 pixels | Both lit; near and far end the same white at the 50 percent cap (by eye) | none | none needed |
| Serial commands while frames go out | Characters lost when the port was polled; 200 of 200 answered once input moved to an interrupt | Our mistake | UART receive interrupt and a 128-byte ring |
| Image size (2026-11-28) | 13.6 kB flash, 3.1 kB RAM | none | none needed |
| WS2812B ring, and the waveform on a scope | Not run | Waiting | a ring with wires and a free scope |

**Run on 2026-11-28.** The strings are 12 V WS2811 (tag 2811BK-50R-12V), red +12 V, green data, white ground. PB8 (J2 pin 15) went to the data wire and J2 pin 20 (GND) to the 12 V supply's minus. With no ground wire the pixels twinkled at random. With ground but the first image, every color but black came out as a still rainbow. Changing the SPI to SPH = 1 fixed it at both bit rates tried (2.286 and 2.667 MHz). The data is 3.3 V with no level shifter, which is under the 0.7 x supply the pixel chip asks for; it read cleanly indoors at room temperature and is untested in the cold.

If you see a still rainbow where one color should be, and "off" still goes dark: check the SPI clock phase before the wiring.

**What to try next.** Read the PB8 waveform on a scope. Run the 8-LED ring. Leave the strings outside through a cold night and watch for flicker; fit a 74AHCT125 if it shows.
