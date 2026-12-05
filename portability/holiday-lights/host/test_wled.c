/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Host tests of the WLED-compatible layer (hl_wled.c): HTTP requests and DDP packets. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../hl.h"
#include "../hl_wled.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static const uint8_t MAC[6] = { 0xa1, 0xb2, 0xc3, 0x04, 0x05, 0x06 };

static size_t http(hl_t *h, const char *req, char *out, size_t cap) { return hl_wled_http(h, req, strlen(req), MAC, "203.0.113.50", out, cap); }

static int content_length_ok(const char *resp)
{
    const char *cl = strstr(resp, "Content-Length: "), *body = strstr(resp, "\r\n\r\n");
    return cl && body && (size_t)atoi(cl + 16) == strlen(body + 4);
}

int main(void)
{
    static hl_t h; char r[3000];
    hl_init(&h, 50);
    size_t n = http(&h, "GET /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r);
    CHECK(n == strlen(r) && n > 0 && strstr(r, "200 OK") && strstr(r, "\"on\":true") && strstr(r, "\"bri\":255") && strstr(r, "\"fx\":0") && strstr(r, "\"len\":50"));
    CHECK(content_length_ok(r));
    CHECK(!strstr(r, "Access-Control"));                                 /* no CORS: a web page cannot read or drive it */
    n = http(&h, "GET /json/info HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r);
    CHECK(n && strstr(r, "\"ver\":\"0.14.4\"") && strstr(r, "\"mac\":\"a1b2c3040506\"") && strstr(r, "\"count\":50") && strstr(r, "\"ip\":\"203.0.113.50\"") && strstr(r, "\"fxcount\":25") && content_length_ok(r));
    n = http(&h, "GET /json/eff HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r);
    CHECK(n && strstr(r, "\"Candy cane\"") && strstr(r, "\"Shimmer\",\"North Star\"]"));
    n = http(&h, "GET /json/si HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r);
    CHECK(n && strstr(r, "\"state\":{") && strstr(r, "\"info\":{"));
    n = http(&h, "GET /json HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r);
    CHECK(n && strstr(r, "\"effects\":[") && strstr(r, "\"palettes\":["));
    n = http(&h, "GET /json/pal HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "[\"Default\"]"));
    n = http(&h, "GET / HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "200 OK") && strstr(r, "text/plain"));
    n = http(&h, "GET /nope HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "404 Not Found"));
    n = http(&h, "OPTIONS /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "204") && strstr(r, "Content-Length: 0"));
    n = http(&h, "DELETE /json HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "400"));
    CHECK(http(&h, "GET /json/info HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, 50) == 0);               /* a small buffer is refused, not overrun */

    /* what the phone app sends */
    n = http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json\r\n\r\n{\"on\":true,\"bri\":128,\"seg\":[{\"fx\":2,\"sx\":128,\"col\":[[255,0,64]]}]}", r, sizeof r);
    CHECK(n && strstr(r, "{\"success\":true}") && h.cfg.on && h.cfg.bright == 50 && h.cfg.mode == HL_TWINKLE);
    CHECK(h.cfg.has_color && h.cfg.color.r == 255 && h.cfg.color.g == 0 && h.cfg.color.b == 64);
    CHECK(h.cfg.speed == 10 + 128u * 390u / 255u);
    n = http(&h, "GET /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n", r, sizeof r);
    CHECK(strstr(r, "\"bri\":128") && strstr(r, "\"fx\":2") && strstr(r, "[[255,0,64]"));
    http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json\r\n\r\n{\"on\":false}", r, sizeof r); CHECK(!h.cfg.on && h.cfg.mode == HL_TWINKLE);
    http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json\r\n\r\n{\"on\":\"t\"}", r, sizeof r); CHECK(h.cfg.on);
    http(&h, "POST /json HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json\r\n\r\n{\"v\":true,\"on\":false,\"bri\":255}", r, sizeof r); CHECK(!h.cfg.on && h.cfg.bright == 100);
    n = http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json\r\n\r\n{\"foo\":1}", r, sizeof r); CHECK(strstr(r, "400"));
    http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json\r\n\r\n{\"seg\":[{\"fx\":99}]}", r, sizeof r); CHECK(h.cfg.mode == HL_TWINKLE);   /* an effect we do not have is ignored */
    http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json\r\n\r\n{\"on\":true,\"seg\":[{\"fx\":3,\"bri\":10}]}", r, sizeof r); CHECK(h.cfg.mode == HL_SNOW && h.cfg.bright == 100);
    /* off really darkens the string */
    h.cfg.on = 0; hl_render(&h, 0); CHECK(hl_current_ma(&h) == 0);
    h.cfg.on = 1;


    /* web safety: Host header and content type */
    n = http(&h, "GET /json/state HTTP/1.1\r\nHost: evil.example\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "403"));
    n = http(&h, "GET /json/state HTTP/1.1\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "403"));
    n = http(&h, "GET /json/state HTTP/1.1\r\nHost: 203.0.113.50:80\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "200 OK"));
    n = http(&h, "GET /json/state HTTP/1.1\r\nhost: Holiday-Lights.LOCAL\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "200 OK"));
    n = http(&h, "GET /json/state HTTP/1.1\r\nHost: 203.0.113.5\r\n\r\n", r, sizeof r); CHECK(n && strstr(r, "403"));          /* a prefix is not a match */
    n = http(&h, "GET /json/state HTTP/1.1\r\nX-Other: 1\r\n\r\nHost: 203.0.113.50", r, sizeof r); CHECK(n && strstr(r, "403")); /* a Host in the body does not count */
    h.cfg.bright = 40;
    n = http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: text/plain\r\n\r\n{\"bri\":255}", r, sizeof r); CHECK(n && strstr(r, "415") && h.cfg.bright == 40);
    n = http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\n\r\n{\"bri\":255}", r, sizeof r); CHECK(n && strstr(r, "415") && h.cfg.bright == 40);
    n = http(&h, "POST /json/state HTTP/1.1\r\nHost: evil.example\r\nContent-Type: application/json\r\n\r\n{\"bri\":255}", r, sizeof r); CHECK(n && strstr(r, "403") && h.cfg.bright == 40);
    n = http(&h, "POST /json/state HTTP/1.1\r\nHost: 203.0.113.50\r\nContent-Type: application/json; charset=utf-8\r\n\r\n{\"bri\":255}", r, sizeof r); CHECK(n && strstr(r, "success") && h.cfg.bright == 100);

    /* DDP from xLights: header flags 0x41 (version 1, push), offset, length, then RGB bytes */
    hl_init(&h, 10); h.cfg.cap = 100; h.cfg.mode = HL_WARM;
    uint8_t pk[10 + 9] = { 0x41, 1, 0x0B, 1, 0, 0, 0, 3, 0, 9, 255, 0, 0, 0, 255, 0, 0, 0, 255 };   /* three pixels from pixel 1 */
    CHECK(hl_ddp_packet(&h, pk, sizeof pk, 1000) == 9);
    hl_render(&h, 1000);
    CHECK(h.px[0].r == 0 && h.px[0].g == 0 && h.px[0].b == 0);          /* a pushed frame starts from black */
    CHECK(h.px[1].r == 255 && h.px[1].g == 0);
    CHECK(h.px[2].g == 255 && h.px[3].b == 255);
    CHECK(h.px[4].r == 0);
    hl_render(&h, 2500); CHECK(h.px[1].r == 255);                       /* still up 1.5 s after the last packet */
    hl_render(&h, 3500); CHECK(h.px[1].g > 0);                          /* 2.5 s: the warm-white mode is back */
    hl_init(&h, 10);                                                    /* default cap 50: DDP cannot go past it */
    hl_ddp_packet(&h, pk, sizeof pk, 0); hl_render(&h, 0);
    CHECK(h.px[1].r == 127 && h.px[2].g == 127);
    uint8_t tc[14 + 3] = { 0x51, 2, 0x0B, 1, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 255, 0 };    /* with a timecode */
    hl_init(&h, 10); h.cfg.cap = 100;
    CHECK(hl_ddp_packet(&h, tc, sizeof tc, 0) == 3); hl_render(&h, 0); CHECK(h.px[0].g == 255);
    uint8_t bad[10] = { 0x01 }; CHECK(hl_ddp_packet(&h, bad, sizeof bad, 0) == -1);
    uint8_t reply[10] = { 0x44 }; CHECK(hl_ddp_packet(&h, reply, sizeof reply, 0) == -1);
    CHECK(hl_ddp_packet(&h, pk, 5, 0) == -1);
    uint8_t big[10 + 3] = { 0x41, 0, 0, 1, 0, 0, 1, 0, 0, 3, 9, 9, 9 };                     /* offset past the end: dropped */
    CHECK(hl_ddp_packet(&h, big, sizeof big, 0) == 3);
    uint8_t cut[10 + 3] = { 0x41, 0, 0, 1, 0, 0, 0, 0, 0, 200, 1, 2, 3 };                    /* length longer than the packet: clipped */
    CHECK(hl_ddp_packet(&h, cut, sizeof cut, 0) == 3);
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
