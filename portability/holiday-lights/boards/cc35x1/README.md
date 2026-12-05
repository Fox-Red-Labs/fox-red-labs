# Holiday lights on the LP-EM-CC35X1 (build only)

`HOME_SSID="<network>" WIFI_ENV=<file with WIFI_PASSWORD=...> ./build.sh` from the repository top. It copies TI's `mqtt_client` demo (Wi-Fi SDK 10.20.00.39) under `out/cc35x1/holiday-lights/`, patches it (the demo's MQTT part is replaced by `wled_run()` once the board has an address; SPI added in SysConfig; engine files added to the makefile) and builds it. The network name and password go into that copy only. About 1 minute.

Image 2026-11-11: FLASH_INT_VEC 0x2114 plus FLASH_NON_SECURE 0x140b46 = 1,322,074 B; DRAM 0x6e3b7 = 451,511 B (FreeRTOS heap 0x4FBF0 = 327,664 B of it); TCM_DRAM 0xa528 = 42,280 B; TCM_CRAM 0x962. Not signed with the Toolbox, not flashed, not run: the board runs the Matter thermostat. `preflight_image.py` warns "no data loaded at the flash base" as it does for every unsigned build.

Hardening: no CORS headers; the Host header must be the board's address or `holiday-lights.local` (403 otherwise, against DNS rebinding); a POST must be `application/json` (415 otherwise, against cross-site forms); each accepted socket has a 2 s receive timeout, a 3 s total deadline and a refusal of any Content-Length that does not fit the 1.1 kB buffer. The WLED app and Home Assistant send both headers and need no CORS.

What it serves: HTTP on port 80 (`GET /json/state`, `/json/info`, `/json/si`, `/json/eff`, `/json/pal`, `/json`; `POST /json/state`; `OPTIONS`) and DDP on UDP 4048 (xLights, one byte offset, RGB). Effect numbers are the engine's modes; the app shows "Holiday Lights". Whether the WLED phone app, Home Assistant's WLED integration and xLights accept it is untested: they need a board, and the app is pointed at the address by hand (no mDNS).

Pixel output: `CONFIG_SPI_LED`, the board file's `LP_SPI0` component (SysConfig names the pins GPIO 27 clock, 28 POCI, 29 PICO). The BoosterPack position of PICO (J2 pin 15 by the standard) is from the board component, not read from a user guide here. `SPI_BIT_RATE` 2,285,714 is the G3507's setting; the CC35X1's actual SPI clock for that request is unmeasured. Bring-up: scope the PICO pin, then a 74AHCT125 and a ring.
