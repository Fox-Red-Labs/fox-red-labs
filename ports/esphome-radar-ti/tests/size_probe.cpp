// SPDX-License-Identifier: BSD-3-Clause
// Gives the parser core a non-inlined entry point so its object size can be measured (tests/size.sh).
#include "../components/ti_mmwave_tracker/tracker_core.h"
using namespace ti_mmwave;
bool probe_feed(Parser &p, uint8_t b) { return p.feed(b); }
bool probe_zone(Zone &z, const Frame &f, uint32_t t) { return zone_on_frame(z, f, t); }
