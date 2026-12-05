<!-- experiment
id: E331
board: LP-EM-CC35X1
date: 2026-11-11
status: in progress
reached: link
line: The same engine plus a WLED-compatible JSON API (state, info, effects, POST) and DDP for xLights builds into a patched copy of TI's Wi-Fi mqtt_client demo for the LP-EM-CC35X1: 1.26 MB of flash slot. 49 host checks cover the HTTP and DDP layer. Not flashed (the board runs a Matter thermostat), so no app or xLights has talked to it.
stop: none
-->
# Can the LP-EM-CC35X1 answer the WLED phone app and xLights and drive the same light engine?

**Short answer.** It builds; nobody has connected to it. The protocol layer is tested on the Mac against the requests the WLED app is documented to send. Whether the real app, Home Assistant and xLights accept the replies is the open part.

Terms: [vocab](../vocab.md). Code: [portability/holiday-lights](../../portability/holiday-lights/README.md), [boards/cc35x1](../../portability/holiday-lights/boards/cc35x1/README.md).

**Question.** Can a few hundred lines on lwIP sockets make the board look like a WLED controller and feed DDP pixels into the show engine, so the lights follow the phone and the sequencer?

**What was expected.** The WLED JSON API is documented, and the app reads `/json/info` and `/json/state` first. A POST of `{"on":true,"bri":128,"seg":[{"fx":2,"col":[[255,0,64]]}]}` should change mode, brightness and color. DDP is a 10-byte header and RGB bytes on UDP 4048.

**What was tried.**

1. `hl_wled.c`: one HTTP request in, one response out (no sockets); a small JSON reader for the keys the app sends; DDP packets into a pixel buffer that replaces the mode for 2 s after the last packet, with the brightness cap still applied.
2. `boards/cc35x1/build.sh`: copy TI's `mqtt_client` demo (it joins the Wi-Fi network), call `wled_run()` once there is an address, add `CONFIG_SPI_LED` from the board file's `LP_SPI0` component, add the engine files to its makefile.

**How far it got.** Linked. The first SPI attempt named pins the module does not have (`SPI1.spi.*`); the board's own `LP_SPI0` component worked. A POSIX mutex has no static initializer in this SDK, so it is initialized at start.

| Check | Result | Cause tag | What fixed it |
|---|---|---|---|
| WLED paths, POST, toggle, Host and Content-Type checks, small buffer, DDP (timecode, clipped, bad flags) | 39 of 49 host checks | none | none needed |
| SysConfig with SPI pins by name | `Cannot set properties of undefined` | Our mistake | Use `$hardware = components.LP_SPI0` |
| Image | 1.26 MB flash slot; 441 kB DRAM including a 328 kB heap | none | none needed |
| App, Home Assistant, xLights against the board | Not run | Waiting | needs the board, a network and a free slot on the bench |

**What to try next.** When the CC35X1 is free: sign and flash with a backup, point the WLED app at the address by hand, read `/json/info` with curl first, send DDP from a script before xLights, scope the PICO pin. Then mDNS so the app finds it, and E1.31.
