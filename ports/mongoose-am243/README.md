# Mongoose 7.24 on the LP-AM243: a device dashboard, REST and MQTT from one R5F core

Mongoose 7.24 runs on one Cortex-R5F core of the LP-AM243 with no change to its source, over the SDK's lwIP sockets and FreeRTOS. It serves a device dashboard, a REST endpoint with uptime, a counter and core temperature, a 1 MiB download and a byte-counting TCP port, and publishes the same values to a Mosquitto broker twice a second. A host script passes 20 of 20 checks in each of 3 fresh RAM loads. The first HTTP reply comes 13.3 to 13.5 s after the load returns, which is the time the board takes to get its DHCP address (the router hands it an IP address). A 1 MiB download runs at 9.9 MB/s.

**What you get**

| Result | Value |
|---|---|
| Host checks | 20 of 20, 3 of 3 loads (`logs/proof-run1.txt` to `proof-run3.txt`) |
| Load to first HTTP reply | 13.32, 13.46, 13.49 s |
| Request, kept-open connection | median 1.00 ms |
| Request, new connection each | median 2.00 ms |
| 1 MiB download | 9.85 to 9.91 MB/s median per run (MB = 1,000,000 bytes) |
| Load size (text + rodata + data) | 370.0 kB, 60.5 kB more than the SDK example (`logs/size.txt`) |
| RAM | 912.1 kB, of which 390.6 kB is heap (the memory the program's malloc draws from); with a 146.5 kB heap 668.0 kB, also 20 of 20 |

1 kB = 1,024 bytes; 1 MiB = 1,048,576 bytes. Every run, with the p95 (the time 95 of 100 requests beat) and maximum times and the expectation set before the first run, is in [RESULTS.md](RESULTS.md).

Terms: [vocab](../../docs/vocab.md), [LP-AM243 FAQ](../../am243x/FAQ.md). **CPSW** is the chip's Ethernet switch, **MAC port 2** its second external port, **PHY 15** the DP83869 chip behind it. **lwIP** is the SDK's TCP/IP stack. **MQTT** is a publish and subscribe protocol; **Mosquitto** is a broker for it. **MCU+ SDK** is the chip's software kit. **RAM load** writes the program to RAM through the debugger, so no flash is written. Checked 2026-12-14 on an Apple-silicon Mac with one LP-AM243 (R5FSS0-0 at 800 MHz). Tool versions are in `logs/tool-versions.txt` (read after the runs); the compiler line is in `logs/size.txt`.

## Source and license

Mongoose 7.24 (tag `7.24`, commit `91b87a6bd8568f101680d4fc0db3d8773f74eb6c`) is licensed under the GNU GPL version 2 or under a commercial license from Cesanta, as its own `LICENSE` says (`third-party/mongoose/LICENSE`, `SOURCE.md`; terms at https://mongoose.ws/licensing/). Its source sits unchanged in `third-party/mongoose/`. The files here that are written against Mongoose's API and linked with it into one image are `board/frl_app.c`, `board/frl_app.h`, `board/mongoose_config.h` and `board/dashboard.html`. `build.sh` also packs the page with Mongoose's own `html2c.js` and `dashboard.js`. If you ship a product that includes this image, GPL version 2 requires you to give everyone who receives it the complete source of the whole firmware, including `board/` here, under GPL version 2; to keep your product code closed, buy the commercial license from Cesanta. Read the terms yourself; this is not legal advice. This folder has no license file of its own and the source headers are unchanged.

## What the SDK has for this board

The MCU+ SDK has lwIP examples for the CPSW (`enet_lwip_cpsw`, `cpsw_lwip_mqtt`, `cpsw_lwip_https` and others) with HTTP, MQTT and iperf building blocks, but no dashboard, REST layer or web UI. Mongoose 7.24 has no AM243x or CPSW driver: a search for AM243, AM64, CPSW and Sitara finds nothing.

## Approach

Mongoose's own TCP/IP stack needs a CPSW driver and none exists; the SDK's lwIP port already handles the CPSW, the PHY and DHCP on this board (`am243x/FAQ.md`). So Mongoose runs with `MG_ENABLE_LWIP=1` (BSD sockets over lwIP) and `MG_ENABLE_FREERTOS=1`, in one FreeRTOS task, inside the SDK's `enet_lwip_cpsw` example.

The cable sits on MAC port 2 (PHY 15): after the load, the second interface got the address (`logs/proof-run1.txt`, "netif 1, MAC port 2"). A ping to the board averaged 0.795 ms, 0.269 to 1.512, 0 of 100 lost (`logs/ping.txt`). The board's address was read from its console; nothing on the network was scanned.

## What is here

- `build.sh` builds `out/mongoose/mongoose.out`, or `out/baseline/baseline.out` (the SDK example alone). It needs `MQTT_URL` set to the computer's broker address and touches no board.
- `board/`: `mongoose_config.h` (lwIP sockets, FreeRTOS, no log, no file system, no TLS), `frl_app.c` and `frl_app.h` (the task: dashboard, `/api/status`, `/api/blob?n=`, a byte-counting sink on port 5002, the MQTT client, core temperature sensor 0), `dashboard.html`, and `stub/sys/` with two empty headers for `sys/stat.h` and `sys/time.h`, which the C library lacks and `mongoose.h` includes under lwIP.
- `host/`: `mg_host.py` and `run3.sh` (one fresh load with 20 checks, three times), `baseline_iperf.py` (the SDK example alone, three iperf runs), `mac_speed.js` and `vtm_probe.js` (read-only debugger reads, no output kept).
- `logs/`: the proof runs, `heap150k-run.txt`, `baseline-iperf.txt`, `ping.txt`, `size.txt`, `tool-versions.txt`.

## Run it

You need CCStudio, the MCU+ SDK for AM243x 12.01.00.33 in the SDK install folder, TI Arm Clang 4.0.4.LTS, SysConfig 1.27.0, Node (Mongoose's page packer), `pip install pyserial`, Mosquitto (`brew install mosquitto`) and iperf 2.

```bash
MQTT_URL=mqtt://<computer address>:1883 ports/mongoose-am243/build.sh mongoose
FRL_PROBE=<probe serial> FRL_IF=<wired interface> PY=<python with pyserial> ports/mongoose-am243/host/run3.sh
```

The build ends with `out/mongoose/mongoose.out` and `size.txt` in place. `FRL_IF` defaults to `en9`. Each of the 3 runs does a debugger system reset, a PHY 15 hardware reset, a RAM load with `am243x/tools/ram_run.js`, starts a broker on the wired interface's address only, then runs the checks. A run prints PASS lines and ends `RESULT 20 of 20`; logs go to `ports/mongoose-am243/logs/`. A power cycle returns the board to its flash firmware.

## What was changed

- Mongoose: nothing.
- The SDK example: its `extPhyMgmt/dp83869.c` is compiled from a copy that also accepts PHY silicon revision 3 (the example binds revision 1 only; `am243x/FAQ.md`). Its application hook starts the Mongoose task, and the SysConfig heap is raised. All of this is in `build.sh`.

## What was measured

Throughput matches the SDK's own iperf server: 93.1 Mbit/s in each Mongoose run and in 3 runs of the SDK example alone (`logs/baseline-iperf.txt`), so Mongoose adds no measurable limit. Why the link stops near 93 Mbit/s was not found. A suspected cause is the SDK's small lwIP TCP window; that was not tested by changing the window. The board's own clock reads 13,163 ms when the address appears in every run, an identical value that is not explained.

Expected before the run (`EXPECTATION.txt`): 450 to 700 kB image, 300 to 500 kB RAM, 35 to 50 s to the first reply. Measured 370.0 kB, 912.1 kB and 13.3 to 13.5 s. The image is smaller than predicted. The RAM is bigger because the build's default heap is 390.6 kB, not the 200 kB predicted. The DHCP address came faster than in the earlier runs of the SDK example (30 to 45 s); the cause was not found.

## Limits

- One board, one cable, one computer. The broker is unauthenticated and was bound to one wired address for each run only.
- Core temperature is sensor 0 through the SDK's conversion table, 31.4 to 32.1 degC, not compared with another thermometer.
- Heap use was not read: 146.5 kB was enough for these checks.
- No flash was written, so no backup was needed. The board runs this image from RAM; a power cycle restores its flash firmware.

## What this does not show

Mongoose with TLS, authentication or over-the-air update; any network path but one wired switch; the cause of the 93.1 Mbit/s ceiling, the identical 13,163 ms or the faster DHCP; the link speed and CPSW frame counters (the scripts that read them are here, their output is not kept).

## FAQ

**The first reply takes 13 s after the load. Is it stuck?** No. The address appears 13.3 s after the load ends (`logs/proof-run1.txt`) and the listener starts at once.

**What do I do next?** Open `http://<board address>/` in a browser for the dashboard, or change the lwIP TCP window and rerun to test the suspected cause above.

**The build stops on a missing `sys/stat.h` or `sys/time.h`.** Add the two empty stub headers in `board/stub/sys/` to the include path, as `build.sh` does. `mongoose.h` includes both headers under lwIP and the SDK's C library has neither; the exact compiler message was not kept in a log, so this rests on the stubs and `build.sh`.

**TCP stops near 93 Mbit/s. Can I get more?** Not found yet: Mongoose and the SDK's own iperf server both read 93.1 Mbit/s (`logs/baseline-iperf.txt`, `logs/proof-run1.txt`). The SDK's small lwIP TCP window is the lead; changing the window was not tested.
