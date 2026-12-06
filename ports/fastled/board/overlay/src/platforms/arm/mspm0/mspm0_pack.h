#pragma once

// IWYU pragma: private

/// @file mspm0_pack.h
/// Packs one frame, in wire order, into a byte buffer: the colour order, the
/// colour correction, the master brightness and the dithering of the strip are
/// applied here by FastLED's own PixelController. Needs nothing from the
/// board, so the Mac harness (ports/fastled/host) includes it as well and
/// compares the bytes with the board's.

#include "pixel_controller.h"
#include "eorder.h"
#include "fl/stl/stdint.h"

namespace fl {

template <EOrder RGB_ORDER>
inline u32 mspm0PackFrame(PixelController<RGB_ORDER> &pixels, u8 *out) {
    u8 *p = out;
    while (pixels.has(1)) {
        *p++ = pixels.loadAndScale0();
        *p++ = pixels.loadAndScale1();
        *p++ = pixels.loadAndScale2();
        pixels.advanceData();
        pixels.stepDithering();
    }
    return (u32)(p - out);
}

}  // namespace fl
