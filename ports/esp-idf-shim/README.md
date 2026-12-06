# ESP-IDF's http_request example builds for the LP-EM-CC35X1 (not run)

Terms: [vocab](../../docs/vocab.md). Experiment: [E336](../../docs/experiments/2026-11-13-cc35x1-network-enablers.md) (2026-11-13). Table: `data/porting/esp-idf.json`. The LP-EM-CC35X1 is TI's Wi-Fi evaluation board; the example makes an HTTP GET over a socket.

**State.** Builds and was not run. Checked 2026-12-06: builds with 0 lines of the example changed (`logs/build-size.txt`). Not run: no image from this port has been flashed or executed on a board, so there is no console log.

`example/http_request_example_main.c` is the `examples/protocols/http_request` example of `espressif/esp-idf` at tag v5.3.1 (its header says Public Domain or CC0), unchanged; `example/SOURCE.md` has the path. It needs `esp_log`, `esp_err`, `nvs_flash_init`, `esp_netif_init`, `esp_event_loop_create_default`, `example_connect` and POSIX sockets. The shim (`esp_shim.c`, 32 lines, plus 11 small headers in `include/`) supplies the names. `nvs_flash_init`, `esp_netif_init`, `esp_event_loop_create_default` and `example_connect` are stubs that return `ESP_OK`; TI's demo has already joined the network. So a clean build shows the example compiles against these names, not that ESP-IDF behavior is reproduced. The sockets are lwIP's (the small TCP/IP stack in TI's SDK) with POSIX names, the same socket calls as on ESP32. Shim licence: BSD-3-Clause; TI's demo copy keeps TI's licence. Source: https://github.com/espressif/esp-idf, tag v5.3.1. `build.sh` copies TI's `mqtt_client` demo, which joins the network and starts lwIP, and calls the example's `app_main()` once the board has an address.

```bash
HOME_SSID="<network name>" WIFI_ENV=<file with WIFI_PASSWORD=...> ports/esp-idf-shim/build.sh
```

Size from `logs/build-size.txt`: 1,256 kB of flash and 472 kB of `.bss` (static RAM; heap and stacks not counted); the byte counts are in the log. Not provided: `esp_wifi_*`, event handlers, `nvs_open` and its key-value calls, `esp_http_client`; see the table in `data/porting/esp-idf.json` for what each becomes.

To rebuild you need the SimpleLink Wi-Fi SDK 10.20.00.39, its toolbox 4.3.23, SysConfig 1.28.0 and TI Arm Clang 5.1.1.LTS. `build.sh` finds them as `tools/frl` does; set `FRL_WIFI_SDK`, `FRL_WIFI_TOOLBOX`, `FRL_SYSCONFIG` or `FRL_TICLANG` if they are elsewhere. The build output goes to `out/cc35x1/esp-idf-shim/`. Nothing here flashes a board. `WIFI_ENV` writes the Wi-Fi password into the built image; do not share the `.out`.

## If it does not work

**`patch point missing: <text>` from `build.sh`.** A different SDK version changed TI's demo. Use SimpleLink Wi-Fi SDK 10.20.00.39.
