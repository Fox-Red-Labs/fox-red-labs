# Holiday lights: one show engine for every board

The code for the front-door light box: a plain-C light engine, the box image for an LP-MSPM33C321A with a sub-1 GHz radio pack, the door radar image, a gateway program, and a Python hub that shows the box in Home Assistant. The build page is [site/project-holiday-lights-box.html](../../site/project-holiday-lights-box.html) ([text](../../docs/builds/holiday-lights-box.md)); what ran and what did not is in [measurements/door-box-2026-11-29.md](measurements/door-box-2026-11-29.md). Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. Problems and fixes: [FAQ.md](FAQ.md); notes for an assistant: [AGENTS.md](AGENTS.md).


A plain-C engine draws 25 light modes and a schedule into a pixel buffer. A board adds only a millisecond clock, an LED driver and a way to receive text commands. Nothing in `hl.c` knows about a board.

## Layout

| Path | What |
|---|---|
| `hl.h`, `hl.c`, `hl_gamma.h` | The engine: pixel buffer, 25 modes, schedule, brightness cap, gamma, current estimate, command line |
| `hl_ws2812.h`, `hl_ws2812.c` | WS2812 / WS2811 frame bytes for a hardware SPI port (3 SPI bits per LED bit); six color orders. Byte-identical to `boosterpacks/audio/halloween/ba_ws2812.c` in GRB order (a host test compares them) |
| `hl_wled.h`, `hl_wled.c` | WLED-compatible HTTP JSON API and DDP (xLights) as functions of one request or datagram; no sockets inside |
| `host/` | `run.sh` (tests, `--report`, `--gifs <dir>`), `test_hl.c`, `test_wled.c`, `preview.c`, `gif.py` |
| `boards/mspm0g3507/` | LP-MSPM0G3507, the board that has run: SPI1 on J2 pin 15 (PB8), S2 steps the mode, UART command line |
| `boards/cc35x1/` | LP-EM-CC35X1: a patched copy of TI's `mqtt_client` demo that serves the WLED API and DDP. Built only |
| `boards/mspm33c321a/` | LP-MSPM33C321A light box: lights, sub-1 GHz radio link, approach input, walk-up look. The `--radio-stacked` build ran at a front door on 2026-11-29 and 2026-11-30. Wiring in `PINS.md` |
| `boards/iwrl6432boost/` | IWRL6432BOOST radar image that raises J2 pin 6 (DCA_LP_HOST_INTR_1) while someone walks up. Ran at a front door on 2026-11-30; it stopped twice early on and, after its door image was written back on 2026-12-05, has triggered reliably in daily use (not yet in a logged run longer than that day's 9.5-minute bench check (8 trips)). It builds with the SDK's own chirp configuration, which was not run (see its README) |
| `link/` | `PROTOCOL.md` (the packet contract) and the C packet code the box uses, with host tests |
| `hub/` | Python hub that signs commands, reads status and publishes to Home Assistant over MQTT; four draft automations in `hub/homeassistant/` (drafts with placeholder entity ids). 42 tests pass; it ran with the gateway and the box on 2026-11-29 and 2026-11-30 |
| `gateway/` | `lights_gateway.c` and `build.sh`: the gateway program for an LP-CC1354P10-1. It prints every packet and sends lights commands, and holds no key. Builds from this repository and TI's F2 SDK; see its README |
| `measurements/` | `door-box-2026-11-29.md`: the measurements of the door build, with method and limits |

## The engine

```c
hl_t show;  hl_init(&show, 50);                    // pixel count, 1 to HL_MAX_PIXELS (256 unless the build sets it)
hl_render(&show, millis());                        // about 30 times a second; fills show.px
send(show.px, show.cfg.count);                     // or hl_ws2812_encode(show.px, n, show.cfg.order, bytes)
hl_command(&show, "mode candy", reply, sizeof reply);   // every transport sends the same text line
```

Brightness: `out = gamma(color) * min(bright, cap) / 100`. `bright` is the user's 0 to 100 percent; `cap` is the builder's ceiling, **50 percent by default** (`HL_DEFAULT_CAP`), so no channel ever passes 127 and 48 ring pixels stay near 1.4 A at 5 V. Current estimate: 60 mA per full-white pixel scaled by (r+g+b)/765 (`hl_current_ma`). Every mode is a pure function of animation time, settings and pixel count (`hl_mode_frame`); the random ones use a seed and a hash, so the same time and seed give the same frame. The wall clock (`time`, `date`) is needed only by countdown and the schedule.

The engine has 25 modes (`modes` prints them all, numbered). After the eleven described here come `greenwhite`, `bluewhite`, `unicorn`, `flash`, `stripes`, `fade`, `police`, `comet`, `redgreen`, `glow`, `starlight`, `embers`, `shimmer`, `northstar`. The first eleven (number, command name): 0 `warm`, 1 `candy`, 2 `twinkle`, 3 `snow`, 4 `chase`, 5 `rainbow`, 6 `breathe`, 7 `candle`, 8 `countdown` (pixels lit = days to December 25; the pixel that goes out next breathes; Christmas Day flashes; no date set blinks pixel 0 amber), 9 `party`. The schedule is a wrapper: `sched 17:00 23:00` turns the string dark outside the window (windows may cross midnight; it waits until `time hh:mm` is set). 10 `colors` (colors that drift slowly with a twinkle: a third of the wheel spread along the string, the palette turning once in about 3 minutes, 3 in 8 pixels sparkling each 2.2 s; added 2026-11-28, seen on two 12 V strings). The host tests check all 25 modes.

Commands (one line, any transport): `mode <name|0-24>`, `pal <rrggbb> [up to four]`, `next`, `prev`, `bright <0-100>`, `cap <0-100>`, `color <rrggbb|off>`, `count <n>`, `speed <10-400>`, `seed <n>`, `order <grb|rgb|brg|rbg|gbr|bgr>`, `date <yyyy-mm-dd>`, `time <hh:mm>`, `sched <hh:mm> <hh:mm>|off`, `on`, `off`, `status`, `modes`, `help`. A reply ends with a newline; `err:` starts a refusal.

`HL_NO_EXT` leaves out the network pixel buffer (DDP) on boards that need the RAM (the G3507 build does).

## Host build

The other host tests (run 2026-12-04, all passing): `link/host/run.sh` 93 checks, `boards/mspm33c321a/host/run.sh` 52 checks, `boards/iwrl6432boost/host/run.sh` 195 checks, and `python3 hub/test_hub.py` 42 tests.

```bash
portability/holiday-lights/host/run.sh                        # engine and WLED-layer tests
portability/holiday-lights/host/run.sh --report               # plus current per mode (the current table in this README)
portability/holiday-lights/host/run.sh --gifs <output folder>
```

Checks (run 2026-12-04): 2,280,376 engine checks and 49 WLED-layer checks, none failing. They cover, for every mode and nine pixel counts (1 to 256) and six brightness and cap settings over 40 s of time: identical frames for identical inputs, no channel above `255 * cap / 100`, current at or under `count * 60 mA * cap`; time near the 32-bit top; seed dependence; color override; the calendar (days to Christmas across leap years and December 26); countdown lit counts; schedule windows including midnight; the clock across a wrap of the millisecond counter; 60 command lines; the encoder against the Halloween driver; the WLED paths, the Host and Content-Type checks and DDP packets.

Mean and peak current per mode, 50 pixels, `bright 100`, `cap 50`, 20 s at 30 frames a second, from the engine's own estimate (not a meter reading):

| Mode | avg mA | peak mA |
|---|---|---|
| warm | 843 | 843 |
| candy | 931 | 949 |
| twinkle | 153 | 237 |
| snow | 154 | 207 |
| chase | 388 | 393 |
| rainbow | 293 | 294 |
| breathe | 290 | 835 |
| candle | 273 | 557 |
| countdown (Dec 8) | 137 | 154 |
| party | 196 | 322 |
| colors | 64 | 97 |

The GIFs draw each pixel as the light the LED makes (the data is gamma-corrected for the LED, so the preview converts it to the screen's sRGB), at the default install: 50-pixel string above a 24-pixel ring.

## Boards

| Board | Image | Run? |
|---|---|---|
| LP-MSPM0G3507 | 13.6 kB flash, 3.1 kB RAM (linker map in `boards/mspm0g3507/maps/`; `HL_MAX_PIXELS` 200, no DDP) | Ran 2026-11-28: 100 pixels on two chained 12 V WS2811 strings, order rgb, power-on mode colors |
| LP-MSPM33C321A | 956,768 of 1 MB flash (build of 2026-12-04; the same source was built and written to the door box on 2026-12-05), 23,437 of 256.0 kB RAM (`--radio-stacked`, 100 pixels, 25 modes, build of 2026-12-04) | `--radio-stacked` ran at a front door on 2026-11-29 and, as the 25-mode image, on 2026-11-30. The build from this repository was written on 2026-12-05, verified against the image, and confirmed a Home Assistant command. The other two builds were built only |
| IWRL6432BOOST | 235.6 kB text, 16.8 kB data, 544.2 kB bss with `door.cfg`, the default build, byte for byte the image that ran (2026-12-21); with the SDK configuration (`APPROACH_CFG=sdk`) the boot image is 256.4 kB | The door image was written to a board 2026-11-29 and wired to the box 2026-11-30; walk-ups triggered; it stopped twice, cause open. The SDK configuration image failed as a door sensor on 2026-12-05 |
| LP-CC1354P10-1 (gateway) | 31.2 kB of main flash (build of 2026-12-04) | Written to the board and checked on its serial port 2026-12-04; on 2026-12-05 it heard the box and carried confirmed commands |
| LP-EM-CC35X1 | 1.26 MB of flash slot, 440.9 kB in DRAM including the 320.0 kB FreeRTOS heap and 41.3 kB in TCM RAM | Built only. Not flashed (the board runs another job) |

Each board folder's README holds its pins and open questions; [boards/mspm33c321a/PINS.md](boards/mspm33c321a/PINS.md) lists every wire of the light box. Not done: E1.31 (sACN), mDNS discovery for the WLED app, presets, a real pixel on the CC35X1.
