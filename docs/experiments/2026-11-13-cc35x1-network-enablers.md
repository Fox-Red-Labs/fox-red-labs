<!-- experiment
id: E336
board: LP-EM-CC35X1
date: 2026-12-05
status: in progress
reached: verified
line: DNS, SNTP, an HTTP client and server, a certificate-checking TLS client and mDNS run on the LP-EM-CC35X1 in one 1,275 kB image: 4 of 4 console runs pass every check, the good certificate gives 200 in about 230 ms and a wrong host name or an untrusted CA is refused; station reconnect and the ESP-IDF example have not run.
stop: none
-->
# Can the LP-EM-CC35X1 get the network blocks that ESP32 engineers expect?

**Short answer.** Yes, after one library setup call that TI's own examples make and the SDK does not document next to mbedTLS. One firmware image holds DNS, SNTP, HTTP client and server, a TLS client with certificate check on mbedTLS, and mDNS. Four runs of it on the board joined the home network in about 6.2 s and passed every check: SNTP 5 of 5, 20 of 20 HTTP requests (median 20 ms), 1 MiB at 8.7 Mbit/s, a good certificate answered 200 in 229 ms (median), a wrong host name and a certificate from another authority were refused, and the board's own HTTP server and mDNS answered a computer on the same network. Not run: station reconnect after an access point loss, Espressif's `http_request` example on the board, connected-idle current.

Terms: [vocab](../vocab.md). 1 kB = 1,024 bytes; 1 MiB = 1,048,576 bytes.

**Question.** Which of the networking blocks that ESP32, NXP RW61x and Infineon Wi-Fi parts ship can an engineer use on the CC35X1 today, and how much ESP-IDF code moves over with a shim?

**Vendor position.** TI's Wi-Fi SDK 10.20.00.39 has `mqtt_client` and `network_terminal` demos. Its lwIP library includes SNTP, mDNS and `httpd`, but no demo uses them, and it has no HTTP client and no altcp TLS layer (checked 2026-11-13 with `tiarmnm` on `lwip.a`). mbedTLS is in the SDK with a client-capable configuration, built with threading hooks that the application must install (found 2026-12-05, below).

**What was expected.** Written before the first run (`portability/net-blocks/logs/EXPECTATION-2026-12-05.txt`): join in 5 to 8 s, SNTP round trips 3 to 20 ms, HTTP median 15 to 40 ms, 1 MiB at 8 to 14 Mbit/s, TLS handshake 300 to 900 ms with the risk in stack, heap or the clock, and the three bad certificates refused.

**What was tried.**

- Host: `portability/net-blocks/nb_core.c` (SNTP build and parse, HTTP head parser, URL splitter) with `host/test_nb_core.c`: 39 checks, 0 failed.
- Board image: `portability/net-blocks/boards/cc35x1/build.sh` patches a copy of TI's `mqtt_client` demo. Console lines start with `NB:`. A computer-side server (`server/nb_server.py`) serves HTTP, two HTTPS ports (one certificate from the trusted test CA, one from another CA) and SNTP. Build: 1,275 kB flash, 475 kB RAM.
- Run: `host/nb_run.py` starts the server, resets the board, holds the console in one process (`host/nb_capture.py`, seconds counted from the reset on the computer's clock, addresses masked before anything is written), and after the board's own server is up it sends five requests to it and asks for `cc35x1.local` over mDNS. Logs: `portability/net-blocks/logs/b120-2026-12-05/`. `host/nb_summary.py` counts each check per run.
- ESP-IDF: `ports/esp-idf-shim/` and `data/porting/esp-idf.json`; Espressif's `http_request` builds unchanged beside a shim (1,256 kB flash). It was not flashed.

**Results, 4 runs of the final image** (SDK 10.20.00.39, TI Arm Clang 5.1.1.LTS, 5 GHz WPA2 network, server on the same network).

| Block | Check | Result |
|---|---|---|
| Join | reset to `IPv4: UP` on the computer's clock (includes about 1.9 s of boot before the first console line) | 6.07, 6.17, 6.19, 8.26 s |
| DNS | a name under `.invalid` fails | 4 of 4, 33 to 140 ms. The demo's own lookup of its MQTT broker's name worked in every run (a real answer from the router); the check of the server's address string printed no line in any run, see limits |
| SNTP | 5 queries per run | 20 of 20 ok; round trip median 10 ms (first of each run 31 to 227 ms, then 5 to 66 ms) |
| SNTP | closed port | times out after 2,000 to 2,001 ms in 4 of 4 |
| Clock | `clock_settime` from SNTP, then mbedTLS's own `mbedtls_time` | rc 0, time within 1 s of the computer's, year 2026 read back by `gmtime_r` |
| HTTP client | 20 GET `/time` per run | 20 of 20 in every run; median 19, 18, 21, 26 ms; worst 84 to 241 ms |
| HTTP client | empty body, 404, truncated body, chunked reply, stalled server, closed port | 200 with 0 bytes, 404, error -4 with 5 bytes, refused (-3), timeout (-2), -1: 4 of 4 runs, none hung |
| HTTP client | bodies of 1 byte, one full TCP segment (1,460), one byte more, 64 kB and 1 MiB | all complete, status 200, 4 of 4; 1 MiB in 880 to 1,083 ms = 7.7 to 9.5 Mbit/s (median 8.7) |
| TLS client | good certificate (connect, handshake, GET) | 200 with verify 0, 222 to 301 ms (median 229); 64 kB over TLS 298 to 314 ms |
| TLS client | wrong host name | refused, verify flag 0x4 (name mismatch), 4 of 4 |
| TLS client | certificate from another CA | refused, verify flag 0x8 (not trusted), 3 of 3 lines seen (1 line lost) |
| TLS client | plain-HTTP port | handshake fails with a timeout, 4 of 4 |
| mDNS | the computer resolves `cc35x1.local` to the board; `_http._tcp` lists `cc35x1-web` | both yes, within 6 s (1 run) |
| HTTP server, port 80 | `/status` JSON | 200 in 32 to 59 ms; unknown path 404; POST 405; 900-byte header without an end gets 431; a request stalled after 8 bytes is closed after 3.01 s; the server answers the next request (1 run) |

**What broke, cause, fix.**

| Step | What happened | Cause tag | Cause and fix |
|---|---|---|---|
| First run | The console went silent after `Phy version` | Tool or docs | TI's `mqtt_client` probes two I2C sensors before joining. On the board as found, the first I2C transfer never returned (cause not found; the demo ran before on the same board). `NB_SKIP_I2C=1` for `build.sh` replaces the transfers with 0; the blocks need no sensor. The stock demo is not changed on disk |
| First run | Every TLS handshake ended in `-0x3000` (`MBEDTLS_ERR_X509_FATAL_ERROR`) with verify flags 0xffffffff, so a good certificate was refused and the refusal checks were empty | Tool or docs | SDK mbedTLS is built with threading ALT, so every mutex lock fails until the application installs the hooks. `gmtime_r` inside mbedTLS then returned NULL (read back in the log: `mbedtls_time` fine, `gmtime_r=NULL`) and the certificate check died before it looked at a date or a signature. Fix: call `mbedtls_threading_set_alt` with the four `threading_mutex_*_pthread` functions of `threading_alt.h`, as the SDK's `network_terminal` does in `network_mbedtls.c`. After it `gmtime_r` returns 2026 and the good certificate gives 200 |
| First run | `Assertion "Function called without core lock" failed` right after the TLS checks; the console then showed only Wi-Fi noise | Our mistake | `mdns_resp_*` was called from the test thread. lwIP here runs with core locking: wrap the calls in `LOCK_TCPIP_CORE()` and `UNLOCK_TCPIP_CORE()`. After it mDNS answers |
| Capture | A crash in the check script on a reset connection | Our mistake | A reset by the board counts as closed; fixed in `nb_run.py` |

The first-run log is kept as `portability/net-blocks/logs/before-fix-2026-12-05-console.log`.

**The line.** The block set runs and its fault cases give the specified answers. A refusal check is only worth something next to a passing good-certificate check: before the threading fix all five TLS cases were refused for the same wrong reason, so the refusals proved nothing. After the fix the good certificate gives 200 and the two bad ones are refused for the right flags.

**Update 2026-12-07.** Both open items ran (rows in `portability/net-blocks/boards/cc35x1/RESULTS-ROWS-2026-12-07.csv`, logs in `portability/net-blocks/logs/b120-2026-12-07/`, 3 boots). DNS: a 3 s wait before the first line stops the demo's prints from eating it. `example.com` and `time.cloudflare.com` resolve through the router with the address printed in 3 of 3 boots (first answer 1.0 to 2.3 s for example.com), the server's address string resolves in 0 to 1 ms, and a name under `.invalid` fails (rc 202) in 3 of 3. Station reconnect: the firmware calls `Wlan_Disconnect`, the link drops within 26 to 52 ms and does not come back by itself, then `Wlan_Connect` to the stored network gives an address 2,610 to 2,615 ms after the call and a first successful HTTP GET 2,671 to 2,841 ms after it, in 9 of 9 cycles (3 per boot). **This is the rejoin after the board's own disconnect, not after the access point drops it:** dropping the access point needs hands and was not done. The board's HTTP server and mDNS answered the computer after the cycles in 3 of 3 boots. Still open: a silent access-point loss, the ESP-IDF example, connected-idle current.

**Coordination with the ESPHome port.** `ports/esphome-ti/components/cc35xx` already has the Wi-Fi backend, mDNS and the native API on the same `mqtt_client` base. Two leads from this work apply there without touching that public repo: the PSA random source (`psa_generate_random`, linked by SysConfig) is the missing random bytes for the Noise encryption, and the SNTP parser can back ESPHome's `time:` platform. The threading hooks and the core lock are now known requirements for any TLS or mDNS code on this chip. Neither lead is done.

**Next moves.** The ESP-IDF `http_request` example against the same server; station reconnect (drop the access point, which needs a person or a controllable access point); BLE GATT from `ble_controller`; the meter.

**Limits.** Four console captures, one run of the computer-side checks of the board's server and mDNS. Join time is read from the computer's clock after a reset, not from the board's timer (the demo prints no time), so it includes the boot before the first line. The first two lines the test thread prints (`start` and the DNS check of the server's address) never appeared in any run: the demo prints at the same moment from another thread on the same UART and the first lines are lost; the address string is not a DNS lookup anyway, so the positive DNS check rests on the demo's own broker lookup, which is not timed. One run lost the `untrusted_ca` line and 4 runs lost the `done` line, found by the line that follows. The first run of the batch joined 2 s later than the others (8.26 s, cause not found, one sample). The server is on the same network and the same radio band as the board; a router that isolates clients would hide the board's own server from the computer (it did not here). TLS ran with one elliptic-curve certificate chain (P-256); an RSA chain was not tried. The free heap was not printed, so no heap figure is claimed. Station reconnect is not in the image. The ESP-IDF example was not run. The board's second run of a block after a long idle was not tried.

**Ask.** None for this experiment.

**Effort.** About 2 hours at the bench, with the board on its probe.

**Verdict.** Works. The three bugs were all in the way the blocks are started (I2C probe, threading hooks, core lock), none in the blocks.
