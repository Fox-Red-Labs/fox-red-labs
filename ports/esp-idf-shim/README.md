# ESP-IDF's http_request example on the LP-EM-CC35X1 with a small shim

Terms: [vocab](../../docs/vocab.md). Experiment: [E336](../../docs/experiments/2026-11-13-cc35x1-network-enablers.md). Table: `data/porting/esp-idf.json`.

**State.** Builds with 0 lines of the example changed; not run (the board was not on USB on 2026-11-13).

`example/http_request_example_main.c` is Espressif's `examples/protocols/http_request` from ESP-IDF v5.3.1 (Public Domain or CC0), unchanged. It needs `esp_log`, `esp_err`, `nvs_flash_init`, `esp_netif_init`, `esp_event_loop_create_default`, `example_connect` and POSIX sockets. The shim (`esp_shim.c`, 60 lines, plus 12 small headers in `include/`) provides those; the sockets are lwIP's with the POSIX names, the same on both chips. `build.sh` copies TI's `mqtt_client` demo, which joins the network and starts lwIP, and calls `app_main()` once the board has an address.

```bash
HOME_SSID="<network name>" WIFI_ENV=<file with WIFI_PASSWORD=...> ports/esp-idf-shim/build.sh
```

1,286,222 B of flash and 483,105 B of RAM. Not provided: `esp_wifi_*`, event handlers, `nvs_open` and its key-value calls, `esp_http_client`; see the table for what each becomes.
