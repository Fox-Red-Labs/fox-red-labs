#pragma once

// IWYU pragma: private

// ok no namespace fl

/// @file is_mspm0.h
/// TI MSPM0 detection for FastLED. The Fox Red Labs Arduino core for the
/// LP-MSPM0G3507 (Cortex-M0+, 32 MHz) passes -D__MSPM0G3507__.
/// That core also defines STM32F1xx (for IRremote), so every dispatcher
/// checks FL_IS_MSPM0 before the STM32 branch.
#if defined(__MSPM0G3507__) || defined(ARDUINO_ARCH_MSPM0)
#define FL_IS_MSPM0
#define FL_IS_ARM_M0_PLUS
#endif
