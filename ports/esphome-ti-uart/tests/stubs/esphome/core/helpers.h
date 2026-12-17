// SPDX-License-Identifier: BSD-3-Clause
// Host-test stub of esphome/core/helpers.h.
#pragma once
#include <algorithm>
#include <cstdint>
namespace esphome {
template<typename T> T clamp(T v, T lo, T hi) { return std::min(std::max(v, lo), hi); }
}  // namespace esphome
