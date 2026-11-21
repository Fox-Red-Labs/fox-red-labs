<!-- experiment
id: E336
board: LP-EM-CC35X1
date: 2026-11-13
status: in progress
reached: link
line: DNS, SNTP, an HTTP client and server, a certificate-checking TLS client and mDNS build into one 1,275 kB image for the LP-EM-CC35X1, and Espressif's http_request example builds on it with 0 lines changed through a 60-line shim; neither has run because the board was not on USB.
stop: none
-->
# Can the LP-EM-CC35X1 get the network blocks that ESP32 engineers expect?

**Short answer.** The code is written and builds; the board has not run it. The SNTP and HTTP parsers pass 39 of 39 host checks. One firmware image holds DNS, SNTP, HTTP client and server, a TLS client with certificate check on mbedTLS, and mDNS. Espressif's `http_request` example (ESP-IDF v5.3.1) builds unchanged beside a shim. A table maps 21 groups of ESP-IDF calls to the SDK; every name was checked against Espressif's public pages and TI's headers.

Terms: [vocab](../vocab.md). 1 kB = 1,024 bytes.

**Question.** Which of the networking blocks that ESP32, NXP RW61x and Infineon Wi-Fi parts ship can an engineer use on the CC35X1 today, and how much ESP-IDF code moves over with a shim?

**Vendor position.** TI's Wi-Fi SDK 10.20.00.39 has `mqtt_client` and `network_terminal` demos. Its lwIP library includes SNTP, mDNS and `httpd`, but no demo uses them, and it has no HTTP client and no altcp TLS layer (checked 2026-11-13 with `tiarmnm` on `lwip.a`). mbedTLS is in the SDK with a client-capable configuration.

**What was expected.** Written before the build: the sockets work as written, SNTP and the HTTP client are small, TLS is the risk (stack size, a clock for the certificate dates, the PSA random source), and ESP-IDF's example needs only logging and start-up stubs.

**What was tried.**

- Host: `portability/net-blocks/nb_core.c` (SNTP build and parse, HTTP head parser, URL splitter) with `host/test_nb_core.c`: 39 checks, 0 failed. They cover short and over-long packets, version 0 and 5, stratum 0, leap alarm, an origin field that does not match, a zero time, NTP era 1 (2036 on), a partial or endless HTTP head, a chunked reply, a bad length and out-of-range ports.
- Board image: `portability/net-blocks/boards/cc35x1/build.sh` patches a copy of TI's `mqtt_client` demo. Console lines start with `NB:`. A Mac-side server (`server/nb_server.py`) serves HTTP, two HTTPS ports (one certificate from the trusted test CA, one from another CA) and SNTP. Build: 1,275 kB flash, 475 kB RAM.
- ESP-IDF: `ports/esp-idf-shim/` and `data/porting/esp-idf.json` (built by `tools/port/esp_idf_table.py`, which also checks every name: `verify` prints OK). The example is Espressif's file, unchanged: 0 lines changed. Build: 1,256 kB flash.

**How far it got.** Built, and host-tested for the parsers.

| Step | Result | Cause tag | What fixed it |
|---|---|---|---|
| Include | the shim's `freertos/FreeRTOS.h` included itself | Our mistake | `#include_next` |
| Compile | `MBEDTLS_ERR_NET_SEND_FAILED` is in a file the SDK does not build; mDNS calls take a TTL | Tool or docs | use the SSL error code; pass 120 |
| Link | `psa_crypto.a` not found | Our mistake | the SysConfig link list already has mbedTLS; no library line |
| Link | `lwip_rand` undefined | Tool or docs | own counter (only the SNTP echo check uses it) |

**The line.** Nothing ran on the board. The LP-EM-CC35X1 was not on USB (probe E10000FQ not listed by `xdsdfu -e`) and it runs the Sparky image, which a two-slot or single-slot network image would replace; a write needs a saved signed bundle first, because it erases the chip. No probe lock was taken and nothing was written. These tests are rows with status `waiting`: HTTP latency and throughput, TLS fault cases, SNTP, DNS and HTTP fault cases. Connected-idle current, station reconnect after an access point loss, BLE GATT peripheral and OTA download are not in this image (OTA is covered by `cc35x1/ota/`).

**Coordination with the ESPHome port.** `ports/esphome-ti/components/cc35xx` already has the Wi-Fi backend, mDNS and the native API on the same `mqtt_client` base. Two leads from this work apply there without touching that public repo: the PSA random source (`psa_generate_random`, linked by SysConfig) is the missing random bytes for the Noise encryption, and the SNTP parser can back ESPHome's `time:` platform. Neither is done.

**Next moves.** With the board back and a go: sign and program the net-blocks image, run `nb_server.py`, read the `NB:` lines, fill the rows; then the ESP-IDF example against the same server; then station reconnect (drop the access point), BLE GATT from `ble_controller`, and the meter.

**Limits.** No block has run on the chip. The shim covers six calls and does not touch `esp_wifi_*`, event handlers, key-value `nvs_*` or `esp_http_client`; the table marks those as mapped, not built. The certificate check depends on the board's clock being set from SNTP, which is unproven.

**Ask.** Plug the LP-EM-CC35X1 on its probe (probe E10000FQ, TGT VDD on EXT, second USB-C into the board) then erase and program it.

**Effort.** About 1.5 hours of agent time, no bench time.

**Verdict.** Good start, not a result. The host tests and the mapping table stand alone; the board numbers decide whether TLS fits in the stack and heap.
