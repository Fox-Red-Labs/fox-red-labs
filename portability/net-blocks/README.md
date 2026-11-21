# Network building blocks on the LP-EM-CC35X1: DNS, SNTP, HTTP, TLS, mDNS

Terms: [vocab](../../docs/vocab.md). 1 kB = 1,024 bytes. Experiment: [E336](../../docs/experiments/2026-11-13-cc35x1-network-enablers.md).

**State.** Builds. The board was not on USB on 2026-11-13 (probe E10000FQ not listed by `xdsdfu -e`), so nothing here has run on it. What ran is the host test of the parts that need no network.

What the firmware does, printed as `NB:` lines on the console (115200), after TI's `mqtt_client` demo joins the Wi-Fi network:

| Block | Test in the firmware |
|---|---|
| DNS | resolve the server name; a name under `.invalid` must fail |
| SNTP | five queries (time and round trip); a closed port must time out in 2 s |
| HTTP client | 20 GET `/time` (median and worst latency); empty body, 404, truncated body, chunked reply (refused), stalled server (times out), closed port; bodies of 1, 1,460, 1,461, 65,536 and 1,048,576 bytes with kbit/s |
| TLS client (mbedTLS) | good certificate gives 200; wrong host name, a certificate from another CA and a plain-HTTP port must each be refused |
| mDNS | `cc35x1.local` and a `_http._tcp` service through lwIP's responder |
| HTTP server | port 80, `/status` JSON; a stalled request, an oversize header and a POST each get an error and the server keeps serving |

Not covered: station reconnect after the access point goes away, BLE GATT peripheral, OTA download (TI's `ota_example` and `cc35x1/ota/` already cover it), connected-idle current (needs a meter). Each is a `waiting` or `not_run` row in `data/results/cc35x1.csv`.

## Files

- `nb_core.c`, `nb_core.h`: SNTP packet build and parse, HTTP response head parser, URL splitter. No board headers.
- `host/test_nb_core.c`: 39 checks. `cd portability/net-blocks/host && cc -Wall -Wextra -I.. test_nb_core.c ../nb_core.c -o /tmp/nbt && /tmp/nbt` prints `39 checks, 0 failed`.
- `boards/cc35x1/netblocks_app.c`, `boards/cc35x1/build.sh`: the firmware and its build. The build copies TI's `mqtt_client` demo, patches it, and makes a throwaway test CA under `out/` (never committed).
- `server/nb_server.py`, `server/make_certs.sh`: the test server for the computer on the same network (HTTP 8080, HTTPS 8443 with the good certificate and 8444 with one from another CA, SNTP on UDP 12300).

## Build and run

```bash
HOME_SSID="<network name>" WIFI_ENV=<file with WIFI_PASSWORD=...> SERVER_IP=<computer address> portability/net-blocks/boards/cc35x1/build.sh
python3 portability/net-blocks/server/nb_server.py out/cc35x1/net-blocks/certs
```

The build prints the linker's flash and RAM use: 1,306,258 B of flash and 486,846 B of RAM, TI Arm Clang 5.1.1.LTS, SimpleLink Wi-Fi SDK 10.20.00.39. Sign and program with the Toolbox as in `cc35x1/AGENTS.md` (the build does not flash).

## Facts from the build

- lwIP's `lwip.a` in the SDK contains the SNTP client, the mDNS responder and `httpd`; it does not contain the altcp TLS layer or an HTTP client. TLS here is mbedTLS directly over sockets.
- The SysConfig-generated link list already adds `mbedtls.a`; adding a library line by hand fails (`cannot find file ... psa_crypto.a`).
- `lwip_rand` is missing from the library: use your own counter.
- `mdns_resp_add_netif` takes a TTL (3 arguments) and `mdns_resp_add_service` takes a TTL before the text callback (8 arguments) in this lwIP.
- The TLS handshake runs on its own 16 kB thread, not on the demo's main task.
- The certificate check needs a real clock; the firmware sets the clock from SNTP with `clock_settime` and prints what `time()` returns. Whether mbedTLS then sees it is one of the things the first run answers.
