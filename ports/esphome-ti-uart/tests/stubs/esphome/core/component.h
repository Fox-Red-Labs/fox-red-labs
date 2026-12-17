// SPDX-License-Identifier: BSD-3-Clause
// Host-test stub of esphome/core/component.h (only the parts uart_component.h and TiUartComponent use).
#pragma once
#include <cstdint>
namespace esphome {
namespace setup_priority { const float BUS = 1000.0f; }
class Component {
 public:
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void loop() {}
  virtual void dump_config() {}
  virtual float get_setup_priority() const { return 0; }
  void mark_failed() { failed_ = true; }
  bool failed_{false};
};
}  // namespace esphome
