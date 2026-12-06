#pragma once

// IWYU pragma: private

// ok no namespace fl

/// @file fastpin_arm_mspm0.h
/// FastPin for the TI MSPM0 Arduino core: GPIO set and clear registers of the
/// pin's port, found through the core's pin tables. The clockless driver here
/// goes through the core's pixel output instead, so FastPin is used only by
/// FastLED's pin helpers and bit-banged SPI chipsets.
#include "platforms/arm/mspm0/is_mspm0.h"

#if defined(FL_IS_MSPM0)
#define FASTLED_NO_PINMAP
#endif
