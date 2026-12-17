# MQTT over TLS on the LP-EM-CC35X1: builds, passes on a Mac, not run on the board

**The MQTT-over-TLS client for the LP-EM-CC35X1 builds (1,205.9 kB of flash, 473.1 kB of RAM) and its protocol logic passes on a Mac, but it has not run on the board** ([why](#why-it-did-not-run)). You get the source, a build script, a test broker, and the back-off and wrong-certificate-authority behavior proven against that broker with a Python client, which is not the board's mbedTLS code. Join time, handshake time and heap use on the chip are not measured. 1 kB = 1,024 bytes.

Terms: [vocab](../../docs/vocab.md). TLS encrypts the connection; a certificate authority (CA) signed the broker's certificate; mbedTLS is TI's TLS library; the broker is the MQTT server; back-off is the growing wait between reconnect tries; QoS 0 sends a message once, unacknowledged; SNTP sets a clock from the network. Board notes: [cc35x1](../../cc35x1/README.md). Every number: [RESULTS.md](RESULTS.md).

## What you get

TI's `mqtt_client` demo in SimpleLink Wi-Fi SDK 10.20.00.39 sends plain MQTT over TCP port 1883, and its `mqtt_settings.h` has no TLS setting (port at line 66; the file has no line naming TLS). This port adds a small MQTT 3.1.1 client (`mqtt_core.c`, no board headers, QoS 0) on top of mbedTLS sockets, with the same TLS setup that `portability/net-blocks` ran on this board ([results rows](../../data/results/cc35x1.csv)).

Designed, not run on a board. By the code, not by a run:

- TLS 1.2 only, server certificate check required, host name checked (`mqtt_tls_app.c` lines 78 to 80 and 96). One CA is trusted: the one `build.sh` puts in the image.
- One refused handshake at start (a broker port whose certificate comes from another CA), then one session: connect, subscribe, one publish every 30 s, ten times (`mqtt_tls_app.c` lines 3 to 4, 33 to 34 and 160).
- After a lost connection, back-off of 5, 10, 20, 40, then 60 s, at most 12 tries (`mqtt_tls_app.c` lines 5 and 39 to 40).
- No scan loop, no ping, no SNTP: the clock is set from the build date (line 157). After the last publish it sends DISCONNECT (line 111) and turns the Wi-Fi link off (line 169).
- The Wi-Fi name comes from a local untracked profile (`cc35x1/netprofile.sh`). With no profile the image joins nothing.

## What ran, and where

All of it on a Mac over the loopback address, with `host/mqtt_broker.py` and `host/mqtt_probe.py` (a Python stand-in for the board's client). None of it is the board.

| Check | Result | Log |
|---|---|---|
| Packet bytes of `mqtt_core.c` against hand-written MQTT 3.1.1 packets | 18 of 18 | `logs/test_mqtt_core.txt` |
| Image builds and links, no join (no profile) | 1,205.9 kB flash, 473.1 kB RAM | `logs/size.txt` |
| Back-off schedule, from the C code | `5 10 20 40 60 60 60` s | `logs/backoff-c.txt` |
| Wrong CA | refused, `unable to get local issuer certificate` (verify code 20); the broker logged `tlsv1 alert unknown ca` | `logs/host-wrongca.log`, `logs/host-broker-run1.log` |
| Good session, 10 publishes at 1 s, one message received | done, TLS 1.2, `ECDHE-ECDSA-AES256-GCM-SHA384` | `logs/host-good.log` |
| Broker stopped 60 s, publishes every 5 s | link lost 08:16:31; tries 2, 3, 4 refused after 5, 10, 20 s; try 5 after 40 s connected 08:17:46, 15 s after the restart; 10 of 10 publishes; 5 tries | `logs/host-reconnect.log`, `logs/host-reconnect-events.log` |

The reconnect run publishes every 5 s, not 30 s, to keep the test short. Host tools: macOS, Python 3 and OpenSSL versions are in logs/tool-versions.txt, read from the Mac after the runs.

Flash and RAM are from the linker map (per-region sizes in [RESULTS.md](RESULTS.md)). The expectation file ([EXPECTATION.txt](EXPECTATION.txt)) said 1,230 to 1,290 kB of flash and 440 to 480 kB of RAM. RAM landed inside the range; flash came in under it at 1,205.9 kB, and the cause was not investigated.

## Why it did not run

- **Board connection.** `get_fuse_data` (a read-only Toolbox command) stops at connect with `PyXds110CommandError ... return error code -615`, and the console prints nothing at 115200 or 921600 (logs/board-state-2026-12-14.txt). Cause unknown, as in [cc35x1/FAQ.md](../../cc35x1/FAQ.md). The earlier attempt ended the same way (`cc35x1/build/zephyr-ti-fork/flash-2026-12-13/RESULT.md`). Nothing was written to the board in this build.
- **Network.** The board's notes ([cc35x1/FAQ.md](../../cc35x1/FAQ.md), "How do I test a CC35X1 Wi-Fi build on a guest network") allow it only on a guest or isolated network. No guest-network profile was set up, so nothing was built with a join.

## What this does not show

That the code runs on the chip. The host client is Python's TLS library, not mbedTLS, so a handshake time or a certificate-parse failure on the board is untested. Over-the-air update, a 5-minute run on the board and a broker restart seen from the board are not run. QoS 1 and 2, retained messages, a password, a client certificate and brokers other than the test one were not tried.

## Steps, once the board connects

This program joins a Wi-Fi network (a 2.4 GHz WPA2 network). Run it on your own network, at a time you choose; it was not run here. Programming overwrites the image now on the board. The program lives in external flash behind the chip's security and the Toolbox has no read-back, so you cannot back up the current image. The way back is another signed image, such as a Network Terminal image from the Toolbox.

Run steps 1, 3, 4 and 5 from the repository top.

1. Make a test CA and broker certificates: `portability/net-blocks/server/make_certs.sh <folder>` (the build does this under `out/`). You should see the folder path printed, with `ca.pem` inside (by the script, line 17, not by a run).
2. On a guest network, write a local file outside git with `WIFI_SSID=` and `WIFI_PASSWORD=`.
3. `NET_PROFILE=<file> BROKER_IP=<this computer's address> ports/mqtt-tls-cc35x1/build.sh`. You should see `ok: .../mqtt_client.out` and the FLASH and RAM rows (by `build.sh` lines 60 to 61; sizes from the build with no profile are in `logs/size.txt`).
4. `python3 ports/mqtt-tls-cc35x1/host/mqtt_broker.py out/cc35x1/mqtt-tls/certs --bind <this computer's address>` (ports 8883 and 8884). You should see `listening port_tag=good tls=1.2 cert=good` and `listening port_tag=bad tls=1.2 cert=bad` (`logs/host-broker-run1.log`, lines 1 and 2).
5. `ports/mqtt-tls-cc35x1/flash.sh <probe serial>`, then read the console: `python3 -m serial.tools.miniterm /dev/cu.usbmodem<probe serial>1 115200`. You should see `MQ:` lines ending in `MQ: radio off wlan_disconnect rc=...` (by `mqtt_tls_app.c` line 171, not by a run).

## If you see this

- `MQ: tls handshake refused rc=... verify=0x...` on the real port: the CA in the image is not the one that signed the broker's certificate, or the clock is off (it is the build date). Rebuild after making the certificates. By the code (`mqtt_tls_app.c` line 103), not by a run on the board; proposed for the board FAQ in BOARD-DOC-LINES.md.
- `[net] no network profile at build time`: the image was built without `NET_PROFILE` and joins nothing by design ([cc35x1/FAQ.md](../../cc35x1/FAQ.md), "The network-blocks build stops with ...").
- `unresolved symbols ... lwip_rand` or `cannot find file ... psa_crypto.a`: see the exact titles in [cc35x1/FAQ.md](../../cc35x1/FAQ.md).

## Files and licence

`mqtt_core.c`, `mqtt_core.h`, `mqtt_tls_app.c`, `build.sh`, `flash.sh`, `host/` (broker, probe, C test), `logs/`, `EXPECTATION.txt`, `RESULTS.md`, `PORT-ENTRY.json`, `RESULTS-ROWS.csv`, `BOARD-DOC-LINES.md`. Tool versions: logs/tool-versions.txt and logs/size.txt.

Source files here carry `SPDX-License-Identifier: BSD-3-Clause`. The folder holds no TI SDK source: `build.sh` copies TI's `mqtt_client` demo from your installed SDK into `out/` at build time, under the SDK's own licence file.
