# Holiday lights on the LP-MSPM0G3507

Build: `./build.sh [--count N] [--order grb|rgb|...] [--mode <name>]` here (`--mode` sets the mode at power-on, default warm; the unit we ran `--count 100 --order rgb --mode colors`) (about 10 s; output in `out/mspm0g3507/holiday-lights/`, git-ignored). `--flash` runs `tools/preflight_image.py`, backs up, writes and verifies through `tools/frl/frl.py`; do not use it on a board that is in use elsewhere. The shipped-image backup of the own unit (probe MG350001) was taken 2026-11-09 and is named `mspm0g3507-MG350001-20261109-215049` in the lab's backup folder.

Image 2026-11-28: 13.6 kB flash, 3.1 kB RAM (linker map `maps/holiday-mspm0g3507.map`). `preflight_image.py`: SAFE. The unit we ran uses `--count 100 --order rgb --mode colors`: two 50-pixel 12 V WS2811 strings (tag 2811BK-50R-12V) chained plug to plug on one data pin, PB8 wired to the string's data wire with no level shifter (whether the 330 ohm resistor was in the line is not recorded). Red, green and blue each read right on the bench webcam with `--order rgb`, and 16 frames over 4 s of warm white show no flicker, at both `spi 5` and `spi 6`. 240 frames over 60 s of solid red show no off-color pixel. The waveform has not been read with a scope.

If the pixels show a still rainbow or the wrong colors while `off` goes dark: the SPI must run with SPH = 1 (`SPI1.phase = "1"` in `holiday.syscfg`). With SPH = 0 the controller puts a 1.5-bit gap after every byte (133 clock cycles a byte against 112 at divider 6), which stretches the pixel bits that straddle a byte. The image before 2026-11-28 had that gap.

S2 steps over the countdown mode while no date is set (it would show one blinking pixel); `mode countdown` still selects it. The board has no clock that survives a power-off, and the mode chosen with S2 is lost at power-off: it starts in the `--mode` it was built with.

Serial input is taken in an interrupt into a 128-byte ring (2026-11-28): 200 of 200 `status` commands sent 120 ms apart were answered, twice, with no retry. Before that the port was polled between frames and dropped characters. Not checked by eye: whether the lights stay clean while commands stream in (the bench camera went offline before that run).

| Function | Pin | Notes |
|---|---|---|
| Pixel data out | J2 pin 15 (PB8), SPI1 PICO | 2.667 MHz (32 MHz / (2 x 6)): one SPI bit 0.375 us, so a 0 is 0.375 us high and a 1 is 0.75 us high, inside the WS2811 fast-mode and WS2812B windows. Unmeasured: no scope on it yet |
| SPI clock | PB9 | SPI1 SCLK toggles at 2.667 MHz on its pin whenever a frame is sent. Leave it unconnected |
| SPI MISO | PB7 (J2 pin 14) | Assigned by SysConfig, unused, leave unconnected |
| Serial | PA10 TX, PA11 RX | 115200 8N1 through the XDS110 backchannel; send the engine's commands |
| Mode button | S2 (PB21) | Steps to the next mode |
| 5 V, ground | J3 pin 21 (5V), J2 pin 20 (GND) | J3 pin 21 is an output: never feed 5 V into it |

The default count is 8 (the 8-LED ring); `count 50` sets a string, up to 200. `--order` sets the color order at power-on (default grb; settings typed over serial are lost at power-off). The cap defaults to 50 percent: two 50-pixel 12 V strings at 0.5 W a pixel (the tag) then draw about 2.1 A at full white instead of 4.2 A. Board command `spi <4-8>` changes the pixel bit rate live: the default is `spi 5`; `spi 6` gives a 0 of 0.4375 us and a 1 of 0.875 us. The outdoor build puts the 74AHCT125 between PB8 and the strings (see the build note).
