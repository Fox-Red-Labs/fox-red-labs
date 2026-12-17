// SPDX-License-Identifier: BSD-3-Clause
// Host-test stub of esphome/core/hal.h: a fake clock that only moves when the code under test waits, and a hook that
// lets the fake UART2 do its background work (DMA, shifting bytes out) during those waits.
#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
namespace esphome {
extern uint32_t g_now_ms;
extern std::function<void()> g_wait_hook;
inline uint32_t millis() { return g_now_ms; }
inline void delay(uint32_t ms) { g_now_ms += ms; if (g_wait_hook) g_wait_hook(); }
inline void yield() { delay(1); }
class InternalGPIOPin {
 public:
  explicit InternalGPIOPin(int n) : n_(n) {}
  int get_pin() const { return n_; }
 private:
  int n_;
};
}  // namespace esphome
