/* SPDX-License-Identifier: BSD-3-Clause. ESP_LOGx on the board's serial console: "I (tick) tag: text", ESP-IDF's format. */
#ifndef ESP_LOG_SHIM_H
#define ESP_LOG_SHIM_H
void esp_log_write(char level, const char *tag, const char *fmt, ...);
unsigned esp_log_timestamp(void);
#define ESP_LOGE(tag, fmt, ...) esp_log_write('E', tag, fmt, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) esp_log_write('W', tag, fmt, ##__VA_ARGS__)
#define ESP_LOGI(tag, fmt, ...) esp_log_write('I', tag, fmt, ##__VA_ARGS__)
#define ESP_LOGD(tag, fmt, ...) ((void)0)
#define ESP_LOGV(tag, fmt, ...) ((void)0)
#endif
