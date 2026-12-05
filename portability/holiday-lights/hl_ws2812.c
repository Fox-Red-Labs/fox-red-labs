/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause. */
#include "hl_ws2812.h"

/* index of the logical channel (0 r, 1 g, 2 b) sent first, second, third */
static const uint8_t ord_tab[6][3] = {
    { 1, 0, 2 }, /* GRB */ { 0, 1, 2 }, /* RGB */ { 2, 0, 1 }, /* BRG */
    { 0, 2, 1 }, /* RBG */ { 1, 2, 0 }, /* GBR */ { 2, 1, 0 }, /* BGR */
};

void hl_ws2812_encode(const hl_rgb_t *px, unsigned n, unsigned order, uint8_t *out)
{
    const uint8_t *ot = ord_tab[order < 6u ? order : 0u];
    unsigned o = 0;
    for (unsigned i = 0; i < n; i++) {
        const uint8_t ch[3] = { px[i].r, px[i].g, px[i].b };
        for (unsigned c = 0; c < 3; c++) {
            uint8_t v = ch[ot[c]];
            uint32_t bits = 0;
            for (int b = 7; b >= 0; b--) bits = (bits << 3) | (((v >> b) & 1u) ? 6u : 4u);
            out[o++] = (uint8_t)(bits >> 16);
            out[o++] = (uint8_t)(bits >> 8);
            out[o++] = (uint8_t)bits;
        }
    }
    for (unsigned t = 0; t < HL_WS_TAIL; t++) out[o++] = 0;
}
