/* SPDX-License-Identifier: BSD-3-Clause. esp_err_t and the check macros of ESP-IDF, same values. */
#ifndef ESP_ERR_SHIM_H
#define ESP_ERR_SHIM_H
#include <stdint.h>
#include <stdlib.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_NOT_SUPPORTED 0x106
#define ESP_ERR_TIMEOUT 0x107
const char *esp_err_to_name(esp_err_t code);
#define ESP_ERROR_CHECK(x) do { esp_err_t rc__ = (x); if (rc__ != ESP_OK) { esp_shim_abort(#x, rc__); } } while (0)
#define ESP_RETURN_ON_ERROR(x, tag, msg) do { esp_err_t rc__ = (x); if (rc__ != ESP_OK) return rc__; } while (0)
void esp_shim_abort(const char *expr, esp_err_t rc);
#endif
