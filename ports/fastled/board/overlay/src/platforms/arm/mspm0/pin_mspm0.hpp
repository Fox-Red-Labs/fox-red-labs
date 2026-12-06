#pragma once

// IWYU pragma: private

/// @file pin_mspm0.hpp
/// Pin functions for the TI MSPM0 Arduino core: thin forwards to the core's
/// own pinMode, digitalWrite, digitalRead, analogRead and analogWrite.

#include "platforms/arm/mspm0/is_mspm0.h"

#if defined(FL_IS_MSPM0)

#include "fl/system/pin.h"
#include "fl/stl/noexcept.h"
// IWYU pragma: begin_keep
#include <Arduino.h>
// IWYU pragma: end_keep

namespace fl {
namespace platforms {

inline void pinMode(int pin, PinMode mode) FL_NO_EXCEPT {
    switch (mode) {
        case PinMode::Output:        ::pinMode(pin, OUTPUT); break;
        case PinMode::Input:         ::pinMode(pin, INPUT); break;
        case PinMode::InputPullup:   ::pinMode(pin, INPUT_PULLUP); break;
        case PinMode::InputPulldown: ::pinMode(pin, INPUT_PULLDOWN); break;
    }
}

inline void digitalWrite(int pin, PinValue val) FL_NO_EXCEPT {
    ::digitalWrite(pin, val == PinValue::High ? HIGH : LOW);
}

inline PinValue digitalRead(int pin) FL_NO_EXCEPT {
    return ::digitalRead(pin) ? PinValue::High : PinValue::Low;
}

inline u16 analogRead(int pin) FL_NO_EXCEPT {
    return static_cast<u16>(::analogRead(pin));
}

inline void analogWrite(int pin, u16 val) FL_NO_EXCEPT {
    ::analogWrite(pin, val);
}

inline void setPwm16(int pin, u16 val) FL_NO_EXCEPT {
    ::analogWrite(pin, val >> 8);
}

inline void setAdcRange(AdcRange /*range*/) FL_NO_EXCEPT {
    // The ADC reference is fixed at VDDA on this core.
}

inline bool needsPwmIsrFallback(int /*pin*/, u32 /*frequency_hz*/) { return true; }
inline int setPwmFrequencyNative(int /*pin*/, u32 /*frequency_hz*/) { return -4; }
inline u32 getPwmFrequencyNative(int /*pin*/) { return 0; }

}  // namespace platforms
}  // namespace fl

#endif  // FL_IS_MSPM0
