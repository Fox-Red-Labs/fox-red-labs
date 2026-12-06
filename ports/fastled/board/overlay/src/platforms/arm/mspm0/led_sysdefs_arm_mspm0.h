#pragma once

// IWYU pragma: private

// ok no namespace fl

#ifndef __INC_LED_SYSDEFS_ARM_MSPM0_H
#define __INC_LED_SYSDEFS_ARM_MSPM0_H

#include "platforms/arm/mspm0/is_mspm0.h"
#include "platforms/arm/is_arm.h"

#ifndef F_CPU
#define F_CPU 32000000UL
#endif

#ifndef VARIANT_MCK
#define VARIANT_MCK F_CPU
#endif

// The core's WS2812 output keeps interrupts off for the whole frame.
#ifndef FASTLED_ALLOW_INTERRUPTS
#define FASTLED_ALLOW_INTERRUPTS 0
#endif

#ifndef FASTLED_USE_PROGMEM
#define FASTLED_USE_PROGMEM 0
#endif

#ifndef FASTLED_NO_PINMAP
#define FASTLED_NO_PINMAP
#endif

#define FASTLED_SPI_BYTE_ONLY

#include "fl/stl/stdint.h"

typedef volatile fl::u32 RoReg;
typedef volatile fl::u32 RwReg;
typedef fl::u32          prog_uint32_t;

#define PROGMEM
#define NO_PROGMEM
#define NEED_CXX_BITS

#endif
