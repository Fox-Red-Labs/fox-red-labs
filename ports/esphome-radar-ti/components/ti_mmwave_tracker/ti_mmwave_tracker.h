// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "tracker_core.h"

namespace esphome {
namespace ti_mmwave_tracker {

class TiMmwaveTracker : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_stale_timeout(uint32_t ms) { this->stale_ms_ = ms; }
  void set_target_count_sensor(sensor::Sensor *s) { this->count_ = s; }
  void set_frames_dropped_sensor(sensor::Sensor *s) { this->dropped_ = s; }
  void set_stream_lost_sensor(sensor::Sensor *s) { this->lost_ = s; }
  void set_has_target_sensor(binary_sensor::BinarySensor *s) { this->has_target_ = s; }
  void set_target_x_sensor(uint8_t slot, sensor::Sensor *s) { this->slot_(slot).x = s; }
  void set_target_y_sensor(uint8_t slot, sensor::Sensor *s) { this->slot_(slot).y = s; }
  void set_target_distance_sensor(uint8_t slot, sensor::Sensor *s) { this->slot_(slot).d = s; }
  void add_zone(binary_sensor::BinarySensor *s, float x_min, float x_max, float y_min, float y_max, uint32_t hold_ms);

 protected:
  struct Slot {
    sensor::Sensor *x{nullptr}, *y{nullptr}, *d{nullptr};
  };
  struct ZoneEntry {
    ::ti_mmwave::Zone z;
    binary_sensor::BinarySensor *s;
  };
  Slot &slot_(uint8_t i) {
    while (this->slots_.size() <= i) this->slots_.push_back(Slot{});
    return this->slots_[i];
  }
  void publish_frame_(const ::ti_mmwave::Frame &f);
  void publish_stale_();

  ::ti_mmwave::Parser parser_;
  std::vector<Slot> slots_;
  std::vector<ZoneEntry> zones_;
  sensor::Sensor *count_{nullptr}, *dropped_{nullptr}, *lost_{nullptr};
  binary_sensor::BinarySensor *has_target_{nullptr};
  uint32_t stale_ms_{5000};
  ::ti_mmwave::StreamWatch watch_{};
  uint32_t last_dropped_{0xFFFFFFFFu};
};

}  // namespace ti_mmwave_tracker
}  // namespace esphome
