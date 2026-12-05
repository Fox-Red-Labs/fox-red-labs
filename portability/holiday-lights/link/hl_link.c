/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Holiday lights link: see hl_link.h and PROTOCOL.md. */
#include <string.h>
#include "hl_link.h"

#define ROTL(x, b) (uint64_t)(((x) << (b)) | ((x) >> (64 - (b))))
#define SIPROUND do { \
    v0 += v1; v1 = ROTL(v1, 13); v1 ^= v0; v0 = ROTL(v0, 32); \
    v2 += v3; v3 = ROTL(v3, 16); v3 ^= v2; \
    v0 += v3; v3 = ROTL(v3, 21); v3 ^= v0; \
    v2 += v1; v1 = ROTL(v1, 17); v1 ^= v2; v2 = ROTL(v2, 32); } while (0)

static uint64_t le64(const uint8_t *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) { v = (v << 8) | p[i]; } return v; }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) { p[i] = (uint8_t)(v >> (8 * i)); } }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

uint64_t hl_siphash24(const uint8_t key[HL_LINK_KEY_LEN], const uint8_t *p, size_t n)
{
    uint64_t k0 = le64(key), k1 = le64(key + 8);
    uint64_t v0 = k0 ^ 0x736f6d6570736575ULL, v1 = k1 ^ 0x646f72616e646f6dULL;
    uint64_t v2 = k0 ^ 0x6c7967656e657261ULL, v3 = k1 ^ 0x7465646279746573ULL;
    const uint8_t *end = p + (n - (n % 8));
    for (; p != end; p += 8) { uint64_t m = le64(p); v3 ^= m; SIPROUND; SIPROUND; v0 ^= m; }
    uint64_t b = (uint64_t)n << 56;
    for (size_t i = 0; i < (n % 8); i++) { b |= (uint64_t)p[i] << (8 * i); }
    v3 ^= b; SIPROUND; SIPROUND; v0 ^= b;
    v2 ^= 0xff; SIPROUND; SIPROUND; SIPROUND; SIPROUND;
    return v0 ^ v1 ^ v2 ^ v3;
}

size_t hl_link_pack_status(uint8_t *o, const hl_link_status_t *s)
{
    o[0] = HL_LINK_MAGIC; o[1] = HL_LINK_T_STATUS; put16(o + 2, s->seq); put32(o + 4, s->nonce); put32(o + 8, s->last_ctr);
    o[12] = s->flags; o[13] = s->mode; o[14] = s->bright; o[15] = s->r; o[16] = s->g; o[17] = s->b; o[18] = s->song;
    put16(o + 19, s->lux); o[21] = s->last_result; put16(o + 22, s->uptime_min);
    return HL_LINK_STATUS_LEN;
}
size_t hl_link_pack_event(uint8_t *o, const hl_link_event_t *e)
{
    o[0] = HL_LINK_MAGIC; o[1] = HL_LINK_T_EVENT; put16(o + 2, e->seq); put32(o + 4, e->nonce);
    o[8] = e->event; o[9] = e->arg; put16(o + 10, e->lux);
    return HL_LINK_EVENT_LEN;
}
unsigned hl_link_type(const uint8_t *p, size_t n)
{
    if (n < 2 || p[0] != HL_LINK_MAGIC || p[1] < 1 || p[1] > 3) { return 0; }
    return p[1];
}
int hl_link_parse_status(hl_link_status_t *s, const uint8_t *p, size_t n)
{
    if (n != HL_LINK_STATUS_LEN || hl_link_type(p, n) != HL_LINK_T_STATUS) { return -1; }
    s->seq = get16(p + 2); s->nonce = get32(p + 4); s->last_ctr = get32(p + 8);
    s->flags = p[12]; s->mode = p[13]; s->bright = p[14]; s->r = p[15]; s->g = p[16]; s->b = p[17]; s->song = p[18];
    s->lux = get16(p + 19); s->last_result = p[21]; s->uptime_min = get16(p + 22);
    return 0;
}
int hl_link_parse_event(hl_link_event_t *e, const uint8_t *p, size_t n)
{
    if (n != HL_LINK_EVENT_LEN || hl_link_type(p, n) != HL_LINK_T_EVENT) { return -1; }
    e->seq = get16(p + 2); e->nonce = get32(p + 4); e->event = p[8]; e->arg = p[9]; e->lux = get16(p + 10);
    return 0;
}

static int text_ok(const uint8_t *t, size_t n)
{
    if (n < HL_LINK_TEXT_MIN || n > HL_LINK_TEXT_MAX) { return 0; }
    for (size_t i = 0; i < n; i++) { if (t[i] < 0x20 || t[i] > 0x7e) { return 0; } }
    return 1;
}

uint32_t hl_link_tag(const uint8_t *p, size_t n, const uint8_t key[HL_LINK_KEY_LEN])
{
    return (uint32_t)hl_siphash24(key, p, n);      /* low 32 bits = first 4 bytes of the little endian 64-bit value */
}

size_t hl_link_pack_command(uint8_t *o, uint32_t nonce, uint32_t ctr, const char *text, size_t n, const uint8_t key[HL_LINK_KEY_LEN])
{
    if (!text_ok((const uint8_t *)text, n)) { return 0; }
    o[0] = HL_LINK_MAGIC; o[1] = HL_LINK_T_COMMAND; put32(o + 2, nonce); put32(o + 6, ctr);
    memcpy(o + HL_LINK_CMD_HDR, text, n);
    put32(o + HL_LINK_CMD_HDR + n, hl_link_tag(o, HL_LINK_CMD_HDR + n, key));
    return HL_LINK_CMD_HDR + n + HL_LINK_TAG_LEN;
}

void hl_link_init(hl_link_state_t *st, uint32_t nonce) { st->nonce = nonce; st->last_ctr = 0; st->last_result = HL_LINK_R_NONE; }

hl_link_acc_t hl_link_accept(hl_link_state_t *st, const uint8_t *p, size_t n, const uint8_t key[HL_LINK_KEY_LEN],
                             char *text, size_t text_cap, size_t *text_len)
{
    if (n < HL_LINK_CMD_MIN || n > HL_LINK_CMD_MAX || hl_link_type(p, n) != HL_LINK_T_COMMAND) { return HL_LINK_ACC_BAD_FORMAT; }
    size_t tl = n - HL_LINK_CMD_HDR - HL_LINK_TAG_LEN;
    if (text_cap < tl + 1) { return HL_LINK_ACC_BAD_FORMAT; }
    uint32_t want = hl_link_tag(p, n - HL_LINK_TAG_LEN, key), got = get32(p + n - HL_LINK_TAG_LEN);
    uint32_t diff = want ^ got;
    if (diff != 0) { st->last_result = HL_LINK_R_BAD_TAG; return HL_LINK_ACC_BAD_TAG; }
    if (get32(p + 2) != st->nonce) { return HL_LINK_ACC_WRONG_NONCE; }
    uint32_t ctr = get32(p + 6);
    if (ctr <= st->last_ctr) { st->last_result = HL_LINK_R_OLD_CTR; return HL_LINK_ACC_OLD_CTR; }
    st->last_ctr = ctr;
    if (!text_ok(p + HL_LINK_CMD_HDR, tl)) { st->last_result = HL_LINK_R_REFUSED; return HL_LINK_ACC_BAD_TEXT; }
    memcpy(text, p + HL_LINK_CMD_HDR, tl); text[tl] = 0;
    if (text_len) { *text_len = tl; }
    st->last_result = HL_LINK_R_OK;
    return HL_LINK_ACC_OK;
}
