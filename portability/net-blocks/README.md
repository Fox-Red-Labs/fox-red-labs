# Network building blocks on the LP-EM-CC35X1: DNS, SNTP, HTTP, TLS, mDNS

Terms: [vocab](../../docs/vocab.md). **SNTP** asks a server for the time; **mDNS** lets other devices find the board by name (`cc35x1.local`); **lwIP** is the small network stack in the SDK; **mbedTLS** is its TLS library. 1 kB = 1,024 bytes. Experiment: [E336](../../docs/experiments/2026-11-13-cc35x1-network-enablers.md).

**State.** Ran on the board, on one home network, 2026-12-05: 4 of 4 console runs passed every check (join 6.2 to 8.3 s to an IPv4 address; HTTP GET median 20 ms; 1 MiB download median 8,688 kbit/s; TLS good-certificate GET median 229 ms; every fault case refused or timed out as expected). Reconnect after the board's own disconnect passed 9 of 9 on 2026-12-07. Logs: `logs/b120-2026-12-05/`, `logs/b120-2026-12-07/`; rows in `data/results/cc35x1.csv` (2026-12-05) and `boards/cc35x1/RESULTS-ROWS-2026-12-07.csv` (2026-12-07; not yet in the results file). The host test of the network-free parts also passes. Built with TI's `mqtt_client` demo and SDK 10.20.00.39, so you need the board and TI's tools set up as in `cc35x1/AGENTS.md`.

What the firmware does, printed as `NB:` lines on the console (115200), after TI's `mqtt_client` demo joins the Wi-Fi network:

| Block | Test in the firmware |
|---|---|
| DNS | resolve the server name; a name under `.invalid` must fail |
| SNTP | five queries (time and round trip); a closed port must time out in 2 s |
| HTTP client | 20 GET `/time` (median and worst latency); empty body, 404, truncated body, chunked reply (refused), stalled server (times out), closed port; bodies of 1, 1,460, 1,461, 65,536 and 1 MiB with kbit/s |
| TLS client (mbedTLS) | good certificate gives 200; wrong host name, a certificate from another CA and a plain-HTTP port must each be refused |
| mDNS | `cc35x1.local` and a `_http._tcp` service through lwIP's responder |
| HTTP server | port 80, `/status` JSON; a stalled request, an oversize header and a POST each get an error and the server keeps serving |

Not covered: reconnect after the access point itself goes away (reconnect after the board's own disconnect is measured), BLE GATT peripheral, OTA download (TI's `ota_example` and `cc35x1/ota/` already cover it), connected-idle current (needs a meter). Each is a `waiting` or `not_run` row in `data/results/cc35x1.csv`, except the access-point case, which is not run and not planned without a switchable access point.

## Files

- `nb_core.c`, `nb_core.h`: SNTP packet build and parse, HTTP response head parser, URL splitter. No board headers.
- `host/test_nb_core.c`: 39 checks. `cd portability/net-blocks/host && cc -Wall -Wextra -I.. test_nb_core.c ../nb_core.c -o /tmp/nbt && /tmp/nbt` prints `39 checks, 0 failed` (output not saved as a log).
- `boards/cc35x1/netblocks_app.c`, `boards/cc35x1/build.sh`: the firmware and its build. The build copies TI's `mqtt_client` demo, patches it, and makes a throwaway test CA under `out/` (never committed).
- `server/nb_server.py`, `server/make_certs.sh`: the test server for the computer on the same network (HTTP 8080, HTTPS 8443 with the good certificate and 8444 with one from another CA, SNTP on UDP 12300).

## Build and run

```bash
NET_PROFILE=<local file with WIFI_SSID= and WIFI_PASSWORD=> SERVER_IP=<computer address> portability/net-blocks/boards/cc35x1/build.sh
python3 portability/net-blocks/server/nb_server.py out/cc35x1/net-blocks/certs
```

**Run it on a guest or isolated network only (2026-12-08).** The image joins nothing unless the build has a network profile (`cc35x1/netprofile.sh`: a local file that git ignores, with `WIFI_SSID=` and `WIFI_PASSWORD=`); `HOME_SSID` and `WIFI_ENV` are no longer read. With a profile it joins that one network and nothing else: the demo's "pick a network by number" fallback is cut out. TI's demo also connected to a public MQTT broker (`broker.hivemq.com`) after the join; that step is cut out too, and the image sleeps after the tests. What it asks of a network, all once and finite after the join: 4 DNS lookups, 6 SNTP queries (the five in the table plus the closed-port test), about 110 HTTP and TLS requests with a 1 MiB download (7.7 to 9.5 Mbit/s over 4 runs, median 8.7, measured 2026-12-05), 3 disconnect-and-rejoin cycles, then an mDNS responder (lwIP: 3 probes 250 ms apart, 1 announcement, silent after; it repeats only on an address or link change) and an HTTP server that answer only when asked. Nothing runs on a timer. The table for all three CC35X1 images is in `ports/xiaozhi/target-cc35x1/NETWORK-LOAD.md`. With no profile the build prints "no network profile at build time" and stops before the join (the 2026-12-08 builds were linked, not flashed; their sizes were not saved).

The 2026-11-13 build printed the linker's flash and RAM use: 1,275 kB of flash and 475 kB of RAM (the flashed image), TI Arm Clang 5.1.1.LTS, SimpleLink Wi-Fi SDK 10.20.00.39. Sign and program with the Toolbox as in `cc35x1/AGENTS.md` (the build does not flash).

## Facts from the build

- lwIP's `lwip.a` in the SDK contains the SNTP client, the mDNS responder and `httpd`; it does not contain the altcp TLS layer or an HTTP client. TLS here is mbedTLS directly over sockets.
- The SysConfig-generated link list already adds `mbedtls.a`; adding a library line by hand fails (`cannot find file ... psa_crypto.a`).
- `lwip_rand` is missing from the library (an unresolved symbol at link; the exact line was not saved): use your own counter.
- The console prints `ERROR rxData_DataPacketDisptcher(): Received VLAN packet - drop it` in runs that passed; the cause was not investigated. These problems are also entries in `cc35x1/FAQ.md`.
- `mdns_resp_add_netif` takes a TTL (3 arguments) and `mdns_resp_add_service` takes a TTL before the text callback (8 arguments) in this lwIP.
- The TLS handshake runs on its own 16 kB thread, not on the demo's main task.
- The certificate check needs a real clock; the firmware sets the clock from SNTP with `clock_settime` and prints what `time()` returns. mbedTLS sees it: the 2026-12-05 run printed `mbedtls_time=1796499413 time()=1796499413 year=2026` (`logs/b120-2026-12-05/run2-console.log`).
