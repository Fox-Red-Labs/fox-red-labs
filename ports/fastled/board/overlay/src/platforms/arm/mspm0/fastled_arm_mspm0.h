#pragma once

// IWYU pragma: private

// ok no namespace fl

#ifndef __INC_FASTLED_ARM_MSPM0_H
#define __INC_FASTLED_ARM_MSPM0_H

#include "platforms/arm/mspm0/is_mspm0.h"
#include "platforms/arm/is_arm.h"
#include "platforms/arm/mspm0/clockless_arm_mspm0.h"

// Default data pin of the examples that say FL_PIN_CLOCKLESS_1: PB8, header J2
// pin 15 (SPI1 MOSI, so the SPI output of the core can use it too).
#ifndef FL_PIN_CLOCKLESS_1
#define FL_PIN_CLOCKLESS_1 40
#endif

#endif
