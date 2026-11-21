/* SPDX-License-Identifier: BSD-3-Clause
 * ESP-IDF subset on the LP-EM-CC35X1: esp_err, esp_log, and the start-up calls of ESP-IDF's examples as no-ops that
 * succeed, because TI's mqtt_client demo (patched by build.sh) has joined the Wi-Fi network and started lwIP before
 * app_main runs. Anything outside this list is not provided: see data/porting/esp-idf.json. */
#include <stdarg.h>
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "uart_term.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "protocol_examples_common.h"

unsigned esp_log_timestamp(void) { return (unsigned)(xTaskGetTickCount() * portTICK_PERIOD_MS); }
void esp_log_write(char level, const char *tag, const char *fmt, ...)
{
    char b[160]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    UART_PRINT("%c (%u) %s: %s\r\n", level, esp_log_timestamp(), tag, b);
}
const char *esp_err_to_name(esp_err_t c) { return c == ESP_OK ? "ESP_OK" : c == ESP_FAIL ? "ESP_FAIL" : c == ESP_ERR_NO_MEM ? "ESP_ERR_NO_MEM" : c == ESP_ERR_INVALID_ARG ? "ESP_ERR_INVALID_ARG" : "ESP_ERR_?"; }
void esp_shim_abort(const char *expr, esp_err_t rc)
{
    UART_PRINT("ESP_ERROR_CHECK failed: %s = %d (%s)\r\n", expr, rc, esp_err_to_name(rc));
    for (;;) vTaskDelay(1000);
}
esp_err_t nvs_flash_init(void) { return ESP_OK; }
esp_err_t esp_netif_init(void) { return ESP_OK; }
esp_err_t esp_event_loop_create_default(void) { return ESP_OK; }
esp_err_t example_connect(void) { return ESP_OK; }
