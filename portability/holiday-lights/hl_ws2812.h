/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Frame encoder for WS2812B and WS2811 pixels on a hardware SPI port: the method of
 * portability/boosterpacks/audio/halloween/ba_ws2812.c (each LED bit becomes three SPI bits, 1 = 110, 0 = 100, at
 * about 2.4 MHz), with the color order chosen per string. For HL_ORDER_GRB the bytes are identical to
 * ba_ws2812_encode (the host test compares them). */
#ifndef HL_WS2812_H
#define HL_WS2812_H
#include "hl.h"

#define HL_WS_BYTES_PER_LED 9u
#define HL_WS_TAIL 2u /* two zero bytes: the line ends low */
#define HL_WS_FRAME_BYTES(n) ((n) * HL_WS_BYTES_PER_LED + HL_WS_TAIL)

/* out holds HL_WS_FRAME_BYTES(n) bytes. */
void hl_ws2812_encode(const hl_rgb_t *px, unsigned n, unsigned order, uint8_t *out);
#endif
