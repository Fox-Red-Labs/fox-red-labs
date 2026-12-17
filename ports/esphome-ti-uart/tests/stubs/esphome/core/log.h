// SPDX-License-Identifier: BSD-3-Clause
// Host-test stub of esphome/core/log.h: log lines go to a vector the test can read.
#pragma once
#include <cinttypes>
#include <cstdio>
#include <string>
#include <vector>
namespace esphome {
struct LogString;
extern std::vector<std::string> g_log;
void test_log(const char *level, const char *tag, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
}  // namespace esphome
#define ESP_LOGE(tag, ...) ::esphome::test_log("E", tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) ::esphome::test_log("W", tag, __VA_ARGS__)
#define ESP_LOGCONFIG(tag, ...) ::esphome::test_log("C", tag, __VA_ARGS__)
#define LOG_STR_ARG(s) (reinterpret_cast<const char *>(s))
