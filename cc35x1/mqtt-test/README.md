# How do you test a TI LP-EM-CC35X1 as an MQTT sensor from a Mac?

**TI's `mqtt_client` example answered 720 of 720 MQTT requests in an hour, median 167.4 ms from publish to reply, with no loss.** A 23-line Python script on the Mac publishes to `cc35xx/GetSensors`, and the board replies on `cc35xx/Sensors` with its temperature and accelerometer readings, so no button press is needed.

Measured 2026-10-09 with Wi-Fi SDK 10.20.00.39, the board on 5 GHz Wi-Fi with its chip antenna, and a Mosquitto 2 broker with no login on a computer on the same network. Rows: `data/results/cc35x1.csv` (`mqtt-sensors-request-reply`, `mqtt`).

| Run | Requests | Gap | Answered | Median | Fastest | Slowest | Loss |
|---|---|---|---|---|---|---|---|
| First | 100 | 1 s | 100 of 100 | 150.4 ms | not recorded | not recorded | 0 % |
| Hour | 720 | 5 s | 720 of 720 | 167.4 ms | 37.6 ms | 1,206.2 ms | 0 %, 3,604 s |

Time is the Mac's clock from publish to the first reply, so it includes the Wi-Fi hop, the broker and the board's two sensor reads. The Wi-Fi link never dropped. The script's own output was seen on 2026-10-09 and not saved; the numbers above are the rows in the CSV.

Terms: [docs/vocab.md](../../docs/vocab.md). Board guide: [cc35x1/README.md](../README.md). Results: [RESULTS-cc35x1.md](../RESULTS-cc35x1.md). Problems and fixes: [MQTT entries in the FAQ](../FAQ.md#mqtt-and-home-assistant).

## Topics and QoS

| Direction | Topic | QoS | Set by |
|---|---|---|---|
| Mac publishes the request, payload `x` | `cc35xx/GetSensors` | 0 | `request_reply.py` |
| Mac subscribes to the reply | `cc35xx/Sensors` | 0 | `request_reply.py` |
| Board subscribes (four topics) | `Broker/To/cc35xx`, `cc35xx/ToggleLED`, `cc35xx/GetFwVersion`, `cc35xx/GetSensors` | 2 | TI example, `mqtt_client_app.c` |
| Board publishes the reply | `cc35xx/Sensors` | 2 | TI example, `mqtt_client_app.c` |

The broker delivers at the lower of the two levels, so the Mac receives the reply at QoS 0.

## Steps

1. Install the Python library: `python3 -m pip install paho-mqtt`. Run a Mosquitto 2 broker that accepts anonymous clients from other computers: put `listener 1883` and `allow_anonymous true` in its config. The example sets username and password to `NULL`, so a broker that asks for a login refuses the board ([FAQ](../FAQ.md#the-board-never-connects-to-my-mqtt-broker-mqtt-event-connack-never-prints)). Use a throwaway broker on a trusted network.
2. Copy `examples/rtos/LP_EM_CC35X1/demos/mqtt_client` from the SDK to a folder outside this repo.
3. In the copy, set your network name and password in `wifi_settings.h` (`AP_SSID`, `AP_PASSWORD`) and the broker in `mqtt_settings.h` (`MQTT_CONNECTION_ADDRESS`, `MQTT_CONNECTION_PORT_NUMBER`). The password ends up in the firmware you program, so keep the copy out of git and program TI's Network Terminal over it when you are done.
4. Build it with the SDK's makefile, giving your own install folders (these are the versions used here):

   ```
   make -C <copy>/freertos/ticlang \
     SIMPLELINK_WIFI_SDK_INSTALL_DIR=/Applications/ti/simplelink_wifi_sdk_10_20_00_39 \
     SIMPLELINK_WIFI_TOOLBOX_INSTALL_DIR=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23 \
     SYSCONFIG_TOOL=/Applications/ti/sysconfig_1.28.0/sysconfig_cli.sh \
     TICLANG_ARMCOMPILER=/Applications/ti/ccs2101/ccs/tools/compiler/ti-cgt-armllvm_5.1.1.LTS \
     GCC_ARMCOMPILER=
   ```

   The image is `mqtt_client.out` in that folder. The board cannot take a `.out` file directly: sign it with the Toolbox's image builder (host side only; give the folder as an absolute path), the same command `cc35x1/prebuild.sh` runs for the blink:

   ```
   make -f /Applications/ti/simplelink_wifi_toolbox_macos_4_3_23/scripts/makefile all \
     SDK_DIR=/Applications/ti/simplelink_wifi_sdk_10_20_00_39 \
     SYSCONFIG_ARTIFACT=<copy>/freertos/ticlang BUILD_DIR=<copy>/freertos/ticlang \
     BUILD_ARTIFACT=<copy>/freertos/ticlang/mqtt_client.out \
     TOOLBOX_DIR=/Applications/ti/simplelink_wifi_toolbox_macos_4_3_23
   ```

   It writes the signed images and `tool_settings.json` into a `toolbox` folder there. Program the board with the Toolbox's `programmer ... programming --tool_settings <copy>/freertos/ticlang/toolbox/tool_settings.json`, as in the board README's ten-minute path (step 4); if it stops with `Path to programming_instructions after path correction couldn't be found`, see [that FAQ entry](../FAQ.md#programming-stops-with-path-to-programming_instructions-after-path-correction-couldnt-be-found). `cc35x1/mqtt-ha/build.sh` runs the same make line on its own copy, with the Home Assistant changes.
5. On boot the serial port (115200 baud) shows `MQTT EVENT: CONNACK` and four `SUBACK` lines. Observed 2026-10-09, not saved.
6. Set `BROKER_HOST` on line 2 of `request_reply.py` to the broker's address, then run the hour test. The arguments are the number of requests, the gap in seconds, the request topic and the reply topic:

```text
python3 cc35x1/mqtt-test/request_reply.py 720 5 cc35xx/GetSensors cc35xx/Sensors
```

The first run used `100 1 cc35xx/GetSensors cc35xx/Sensors`. The script prints one line with requests sent, replies, loss and unsolicited messages, one line with the minimum, median, mean and maximum in ms, and the first reply's bytes. A request with no reply within 4 s (or the gap, if shorter) counts as lost ([FAQ](../FAQ.md#my-mqtt-request-script-prints-replies-0-or-a-loss-above-0)). Output observed 2026-10-09, not saved.

## Which build this page uses

This page uses TI's example with two hand edits and nothing else changed: the example publishes only when a request arrives, at QoS 2. The walkthrough uses `cc35x1/mqtt-ha/build.sh` instead, which takes the network name and broker from environment variables (`HOME_SSID`, `WIFI_ENV`, `BROKER_HOST`, `BROKER_PORT`) so nothing is typed into a file. It also changes the example:

| | This page (TI example) | `mqtt-ha/build.sh` |
|---|---|---|
| Publishes readings | when a request arrives, `cc35xx/Sensors` at QoS 2 | on a request and every 10 s; also `cc35x1/t`, `cc35x1/ax`, `cc35x1/ay`, `cc35x1/az` at QoS 0 |
| Home Assistant discovery | none | four retained configs at QoS 0 under `homeassistant/sensor/cc35x1_*/config` |

The latency numbers above are from the TI example. The `build.sh` image was seen to appear in Home Assistant on 2026-10-09 and its latency was not measured.

## Next

- [FAQ: MQTT and Home Assistant problems](../FAQ.md#mqtt-and-home-assistant)
