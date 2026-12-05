/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * WLED-compatible network layer for the holiday light engine, with no sockets in it: the board's TCP task hands it
 * one HTTP request and sends back what it returns; its UDP task hands it each datagram on port 4048.
 *
 * What the WLED phone app and Home Assistant's WLED integration need, as seen from WLED's JSON API documentation
 * (kno.wled.ge/interfaces/json-api): GET /json/state, /json/info, /json/si, /json/eff, /json/pal, /json, and POST
 * /json/state (or /json) with {"on":true,"bri":128,"seg":[{"fx":2,"sx":128,"col":[[255,0,0]]}]}. Effect numbers are the
 * engine's modes (0 warm ... 9 party); speed sx 0-255 is the engine's 10 to 400 percent; bri 0-255 is the engine's
 * 0-100 percent; col[0] is the engine's color. Not implemented: WebSocket, presets, palettes (one is listed), several
 * segments (one is reported), nightlight, mDNS (the app is pointed at the board's IP address by hand).
 *
 * Web safety: no CORS headers are sent, the Host header must be `ip` or HL_WLED_MDNS_NAME (403 otherwise: blocks DNS
 * rebinding), and a POST must be Content-Type application/json (415 otherwise: blocks cross-site forms). The WLED app
 * and Home Assistant are native clients and need neither CORS nor anything else removed.
 */
#ifndef HL_WLED_H
#define HL_WLED_H
#include "hl.h"

#define HL_WLED_MDNS_NAME "holiday-lights.local"   /* the other Host a request may carry */

/* req: a complete HTTP request (headers, and the body for a POST). Writes a complete HTTP response to out and returns
 * its length, or 0 when out is too small. `mac` is 6 bytes (shown in /json/info); `ip` is a text address. */
size_t hl_wled_http(hl_t *h, const char *req, size_t req_len, const uint8_t mac[6], const char *ip, char *out, size_t cap);

#ifndef HL_NO_EXT
/* One DDP datagram (UDP port 4048), as xLights sends it. Returns the number of pixel bytes taken, or -1 for a packet
 * that is not DDP pixel data. A DDP query or status request is ignored. */
int hl_ddp_packet(hl_t *h, const uint8_t *pkt, size_t len, uint32_t now_ms);
#endif
#endif
