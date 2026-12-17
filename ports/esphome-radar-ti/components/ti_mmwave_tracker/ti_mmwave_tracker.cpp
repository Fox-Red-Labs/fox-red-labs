// SPDX-License-Identifier: BSD-3-Clause
#include "ti_mmwave_tracker.h"
#include "esphome/core/log.h"

namespace esphome {
namespace ti_mmwave_tracker {

static const char *const TAG = "ti_mmwave_tracker";

void TiMmwaveTracker::add_zone(binary_sensor::BinarySensor *s, float x_min, float x_max, float y_min, float y_max,
                               uint32_t hold_ms) {
  ZoneEntry e{};
  e.z.x_min = x_min;
  e.z.x_max = x_max;
  e.z.y_min = y_min;
  e.z.y_max = y_max;
  e.z.hold_ms = hold_ms;
  e.s = s;
  this->zones_.push_back(e);
}

void TiMmwaveTracker::setup() { ::ti_mmwave::watch_start(this->watch_, this->stale_ms_, millis()); }

void TiMmwaveTracker::loop() {
  uint8_t buf[64];
  int budget = 512;  // bytes per loop pass, so a burst cannot starve the other components
  while (budget > 0) {
    size_t n = this->available();
    if (n == 0) break;
    if (n > sizeof buf) n = sizeof buf;
    if (n > (size_t) budget) n = budget;
    if (!this->read_array(buf, n)) break;
    budget -= (int) n;
    for (size_t i = 0; i < n; i++) {
      if (this->parser_.feed(buf[i])) {
        ::ti_mmwave::watch_on_frame(this->watch_, millis());
        this->publish_frame_(this->parser_.frame());
      }
    }
  }
  uint32_t now = millis();
  for (auto &e : this->zones_) e.s->publish_state(::ti_mmwave::zone_tick(e.z, now));
  if (::ti_mmwave::watch_tick(this->watch_, now)) {
    ESP_LOGW(TAG, "Stream lost: no frame for %u ms (event %u)", (unsigned) this->stale_ms_,
             (unsigned) this->watch_.lost_events);
    this->publish_stale_();
  }
}

void TiMmwaveTracker::publish_frame_(const ::ti_mmwave::Frame &f) {
  uint32_t now = millis();
  if (this->count_ != nullptr) this->count_->publish_state(f.count);
  if (this->has_target_ != nullptr) this->has_target_->publish_state(f.count > 0);
  for (size_t i = 0; i < this->slots_.size(); i++) {
    const Slot &s = this->slots_[i];
    bool have = i < f.stored;
    if (s.x != nullptr) s.x->publish_state(have ? f.targets[i].x : NAN);
    if (s.y != nullptr) s.y->publish_state(have ? f.targets[i].y : NAN);
    if (s.d != nullptr) s.d->publish_state(have ? f.targets[i].distance() : NAN);
  }
  for (auto &e : this->zones_) e.s->publish_state(::ti_mmwave::zone_on_frame(e.z, f, now));
  if (this->dropped_ != nullptr) {
    const ::ti_mmwave::Stats &st = this->parser_.stats();
    uint32_t d = st.dropped_torn + st.dropped_bad_length;
    if (d != this->last_dropped_) {
      this->last_dropped_ = d;
      this->dropped_->publish_state(d);
    }
  }
}

void TiMmwaveTracker::publish_stale_() {
  // No frames: say "unknown" instead of keeping the last position, and clear occupancy and zones at once.
  if (this->count_ != nullptr) this->count_->publish_state(NAN);
  if (this->has_target_ != nullptr) this->has_target_->publish_state(false);
  if (this->lost_ != nullptr) this->lost_->publish_state(this->watch_.lost_events);
  for (auto &e : this->zones_) {
    ::ti_mmwave::zone_clear(e.z);
    e.s->publish_state(false);
  }
  for (auto &s : this->slots_) {
    if (s.x != nullptr) s.x->publish_state(NAN);
    if (s.y != nullptr) s.y->publish_state(NAN);
    if (s.d != nullptr) s.d->publish_state(NAN);
  }
}

void TiMmwaveTracker::dump_config() {
  ESP_LOGCONFIG(TAG, "TI mmWave tracker:");
  ESP_LOGCONFIG(TAG, "  Max targets: %d", TI_MMWAVE_MAX_TARGETS);
  ESP_LOGCONFIG(TAG, "  Zones: %u", (unsigned) this->zones_.size());
  ESP_LOGCONFIG(TAG, "  Stream lost after: %u ms", (unsigned) this->stale_ms_);
  LOG_SENSOR("  ", "Target count", this->count_);
}

}  // namespace ti_mmwave_tracker
}  // namespace esphome
