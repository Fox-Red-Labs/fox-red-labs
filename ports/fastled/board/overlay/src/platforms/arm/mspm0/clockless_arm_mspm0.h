#pragma once

// IWYU pragma: private

/// @file clockless_arm_mspm0.h
/// Clockless (WS2812 family, 800 kHz) output for the TI MSPM0 Arduino core.
///
/// FastLED's own drivers need a cycle counter or timing assembly per core.
/// The MSPM0 core already ships a tested 800 kHz output, psoc6_show(), written
/// for Adafruit_NeoPixel (three 14-cycle slots per LED bit at 32 MHz, written
/// to the pin's GPIO set and clear registers, any pin, interrupts off for the
/// frame). This controller packs the frame in wire order (mspm0_pack.h) and
/// hands the buffer to that function. The pulse widths are the core's, so the
/// chipset timing is checked at compile time (800 kHz class), not used.
///
/// fl_mspm0_tap(): a weak hook. A sketch that defines it receives each packed
/// frame before it goes out (the test sketch uses it to capture the stream).

#include "platforms/arm/mspm0/is_mspm0.h"

#if defined(FL_IS_MSPM0)

#include "fl/stl/stdint.h"
#include "fl/stl/noexcept.h"
#include "fl/chipsets/timing_traits.h"
#include "pixel_controller.h"
#include "cpixel_ledcontroller.h"
#include "eorder.h"
#include "fastled_delay.h"
#include "platforms/arm/mspm0/mspm0_pack.h"

extern "C" void psoc6_show(uint8_t pin, uint8_t *pixels, uint32_t numBytes, bool is800KHz);
extern "C" void fl_mspm0_tap(const uint8_t *wire, uint32_t numBytes) __attribute__((weak));

namespace fl {

#define FL_CLOCKLESS_CONTROLLER_DEFINED 1

template <u8 DATA_PIN, typename TIMING, EOrder RGB_ORDER = RGB,
          int XTRA0 = 0, bool FLIP = false, int WAIT_TIME = 280>
class ClocklessController : public CPixelLEDController<RGB_ORDER> {
    static_assert(TimingTraits<TIMING>::BIT_PERIOD < 1500,
                  "MSPM0 core: 800 kHz chipsets only (WS2812, WS2812B, SK6812, WS2811 fast mode)");
    CMinWait<WAIT_TIME> mWait;
    u8 *mBuf;
    u32 mCap;

public:
    ClocklessController() FL_NO_EXCEPT : mBuf(nullptr), mCap(0) {}
    ~ClocklessController() { delete[] mBuf; }

    virtual void init() FL_NO_EXCEPT { ::pinMode(DATA_PIN, OUTPUT); }

    virtual void showPixels(PixelController<RGB_ORDER> &pixels) FL_NO_EXCEPT {
        const u32 n = (u32)pixels.size() * 3;
        if (n > mCap) {
            delete[] mBuf;
            mBuf = new u8[n];
            mCap = mBuf ? n : 0;
            if (!mBuf) return;
        }
        mspm0PackFrame(pixels, mBuf);
        if (fl_mspm0_tap) fl_mspm0_tap(mBuf, n);
        mWait.wait();
        psoc6_show(DATA_PIN, mBuf, n, true);
        mWait.mark();
    }
};

}  // namespace fl

#endif  // FL_IS_MSPM0
