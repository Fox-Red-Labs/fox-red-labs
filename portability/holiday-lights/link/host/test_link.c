/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Host tests of the lights link (hl_link.c). Build and run with host/run.sh.
 * `test_link --vectors` prints packed packets, one per line, for hub/test_hub.py to compare byte for byte:
 *   status <hex> | event <hex> | cmd <nonce> <ctr> <text-hex> <packet-hex> | acc <packet-hex> <result> <last_ctr> <last_result>  (key is 00 01 .. 0f) */
#include <stdio.h>
#include <string.h>
#include "../hl_link.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint8_t KEY[16];
static uint8_t KEY2[16] = { 0xde, 0xad, 0xbe, 0xef, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };

static const uint8_t SIP_REF[16][8] = {     /* reference vectors of the SipHash paper: key 00..0f, input 00..(i-1) */
    { 0x31, 0x0e, 0x0e, 0xdd, 0x47, 0xdb, 0x6f, 0x72 }, { 0xfd, 0x67, 0xdc, 0x93, 0xc5, 0x39, 0xf8, 0x74 },
    { 0x5a, 0x4f, 0xa9, 0xd9, 0x09, 0x80, 0x6c, 0x0d }, { 0x2d, 0x7e, 0xfb, 0xd7, 0x96, 0x66, 0x67, 0x85 },
    { 0xb7, 0x87, 0x71, 0x27, 0xe0, 0x94, 0x27, 0xcf }, { 0x8d, 0xa6, 0x99, 0xcd, 0x64, 0x55, 0x76, 0x18 },
    { 0xce, 0xe3, 0xfe, 0x58, 0x6e, 0x46, 0xc9, 0xcb }, { 0x37, 0xd1, 0x01, 0x8b, 0xf5, 0x00, 0x02, 0xab },
    { 0x62, 0x24, 0x93, 0x9a, 0x79, 0xf5, 0xf5, 0x93 }, { 0xb0, 0xe4, 0xa9, 0x0b, 0xdf, 0x82, 0x00, 0x9e },
    { 0xf3, 0xb9, 0xdd, 0x94, 0xc5, 0xbb, 0x5d, 0x7a }, { 0xa7, 0xad, 0x6b, 0x22, 0x46, 0x2f, 0xb3, 0xf4 },
    { 0xfb, 0xe5, 0x0e, 0x86, 0xbc, 0x8f, 0x1e, 0x75 }, { 0x90, 0x3d, 0x84, 0xc0, 0x27, 0x56, 0xea, 0x14 },
    { 0xee, 0xf2, 0x7a, 0x8e, 0x90, 0xca, 0x23, 0xf7 }, { 0xe5, 0x45, 0xbe, 0x49, 0x61, 0xca, 0x29, 0xa1 } };

static void test_siphash(void)
{
    uint8_t in[16];
    for (int i = 0; i < 16; i++) { in[i] = (uint8_t)i; }
    for (int n = 0; n < 16; n++) {
        uint64_t h = hl_siphash24(KEY, in, (size_t)n); uint8_t b[8];
        for (int i = 0; i < 8; i++) { b[i] = (uint8_t)(h >> (8 * i)); }
        CHECK(memcmp(b, SIP_REF[n], 8) == 0);
    }
    CHECK(hl_siphash24(KEY, in, 15) == 0xa129ca6149be45e5ULL);      /* the paper's own worked example */
    CHECK(hl_siphash24(KEY, in, 0) == 0x726fdb47dd0e0e31ULL);
    CHECK(hl_siphash24(KEY, in, 15) != hl_siphash24(KEY2, in, 15));
}

static void test_status_event(void)
{
    hl_link_status_t s = { 0xBEEF, 0x11223344u, 0x55667788u, 0x0b, 10, 100, 0xff, 0x80, 0x01, 7, 0xFFFF, 4, 65535 }, t;
    uint8_t b[32];
    CHECK(hl_link_pack_status(b, &s) == 24);
    CHECK(b[0] == 'H' && b[1] == 1);
    CHECK(b[2] == 0xEF && b[3] == 0xBE && b[4] == 0x44 && b[7] == 0x11 && b[8] == 0x88 && b[11] == 0x55);
    CHECK(b[12] == 0x0b && b[13] == 10 && b[14] == 100 && b[15] == 0xff && b[16] == 0x80 && b[17] == 1 && b[18] == 7);
    CHECK(b[19] == 0xff && b[20] == 0xff && b[21] == 4 && b[22] == 0xff && b[23] == 0xff);
    memset(&t, 0, sizeof t);
    CHECK(hl_link_parse_status(&t, b, 24) == 0 && memcmp(&s, &t, sizeof s) == 0);
    CHECK(hl_link_type(b, 24) == 1);
    CHECK(hl_link_parse_status(&t, b, 23) == -1 && hl_link_parse_status(&t, b, 25) == -1);
    b[0] = 'S'; CHECK(hl_link_parse_status(&t, b, 24) == -1 && hl_link_type(b, 24) == 0); b[0] = 'H';
    b[1] = 3; CHECK(hl_link_parse_status(&t, b, 24) == -1); b[1] = 1;

    hl_link_event_t e = { 0x0102, 0xCAFEF00Du, 4, 9, 1234 }, f;
    CHECK(hl_link_pack_event(b, &e) == 12);
    CHECK(b[0] == 'H' && b[1] == 3 && b[2] == 2 && b[3] == 1 && b[4] == 0x0d && b[7] == 0xca && b[8] == 4 && b[9] == 9 && b[10] == (1234 & 255) && b[11] == (1234 >> 8));
    memset(&f, 0, sizeof f);
    CHECK(hl_link_parse_event(&f, b, 12) == 0 && memcmp(&e, &f, sizeof e) == 0);
    CHECK(hl_link_parse_event(&f, b, 11) == -1 && hl_link_parse_event(&f, b, 13) == -1);
    b[1] = 1; CHECK(hl_link_parse_event(&f, b, 12) == -1);
    CHECK(hl_link_type(b, 1) == 0 && hl_link_type(b, 0) == 0);
}

static hl_link_acc_t accept(hl_link_state_t *st, const uint8_t *p, size_t n, const uint8_t *key, char *txt, size_t *tl)
{
    return hl_link_accept(st, p, n, key, txt, 64, tl);
}

static void test_command(void)
{
    uint8_t p[64]; char txt[64]; size_t tl = 99;
    hl_link_state_t st; hl_link_init(&st, 0xA1B2C3D4u);
    CHECK(st.last_ctr == 0 && st.last_result == 0);

    size_t n = hl_link_pack_command(p, 0xA1B2C3D4u, 1, "mode colors", 11, KEY);
    CHECK(n == 25 && p[0] == 'H' && p[1] == 2 && p[2] == 0xD4 && p[5] == 0xA1 && p[6] == 1 && p[7] == 0);
    CHECK(memcmp(p + 10, "mode colors", 11) == 0);
    CHECK(hl_link_tag(p, n - 4, KEY) == (uint32_t)p[n - 4] + ((uint32_t)p[n - 3] << 8) + ((uint32_t)p[n - 2] << 16) + ((uint32_t)p[n - 1] << 24));
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK);
    CHECK(tl == 11 && strcmp(txt, "mode colors") == 0 && st.last_ctr == 1 && st.last_result == HL_LINK_R_OK);

    /* replay: the same packet again */
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OLD_CTR && st.last_result == HL_LINK_R_OLD_CTR && st.last_ctr == 1);
    /* the same counter, other text; a lower counter */
    n = hl_link_pack_command(p, st.nonce, 1, "off", 3, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OLD_CTR);
    n = hl_link_pack_command(p, st.nonce, 0, "off", 3, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OLD_CTR);
    /* a jump forward is fine; the counter need not be consecutive */
    n = hl_link_pack_command(p, st.nonce, 1000, "on", 2, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK && st.last_ctr == 1000 && strcmp(txt, "on") == 0);
    n = hl_link_pack_command(p, st.nonce, 999, "off", 3, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OLD_CTR && st.last_ctr == 1000);
    n = hl_link_pack_command(p, st.nonce, 0xFFFFFFFFu, "off", 3, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK && st.last_ctr == 0xFFFFFFFFu);
    n = hl_link_pack_command(p, st.nonce, 0xFFFFFFFFu, "on", 2, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OLD_CTR);       /* counter exhausted: nothing more is accepted until power-on */

    /* fresh state: the first counter must be at least 1 */
    hl_link_init(&st, 7);
    n = hl_link_pack_command(p, 7, 0, "on", 2, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OLD_CTR);
    n = hl_link_pack_command(p, 7, 1, "on", 2, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK);

    /* wrong nonce (signed correctly): no state change */
    hl_link_init(&st, 7);
    n = hl_link_pack_command(p, 8, 5, "on", 2, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_WRONG_NONCE && st.last_ctr == 0 && st.last_result == 0);
    /* after a power cycle (new nonce) an old packet is dead, even with a high counter */
    n = hl_link_pack_command(p, 7, 50, "on", 2, KEY);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK);
    hl_link_init(&st, 9);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_WRONG_NONCE);

    /* bad tag: every single bit of the packet flipped; wrong key */
    hl_link_init(&st, 7);
    n = hl_link_pack_command(p, 7, 3, "bright 60", 9, KEY);
    int all_bad = 1;
    for (size_t i = 0; i < n * 8; i++) {
        uint8_t q[64]; memcpy(q, p, n); q[i / 8] ^= (uint8_t)(1u << (i % 8));
        hl_link_acc_t r = accept(&st, q, n, KEY, txt, &tl);
        if (i / 8 < 2) { if (r != HL_LINK_ACC_BAD_FORMAT) { all_bad = 0; } }          /* 'H' or the type changed: not a command */
        else if (r != HL_LINK_ACC_BAD_TAG) { all_bad = 0; }
    }
    CHECK(all_bad && st.last_ctr == 0);
    CHECK(accept(&st, p, n, KEY2, txt, &tl) == HL_LINK_ACC_BAD_TAG && st.last_result == HL_LINK_R_BAD_TAG);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK && st.last_result == HL_LINK_R_OK);   /* the good one still works after the bad ones */

    /* text length extremes */
    hl_link_init(&st, 7);
    char t40[41]; for (int i = 0; i < 40; i++) { t40[i] = (char)('a' + i % 26); } t40[40] = 0;
    n = hl_link_pack_command(p, 7, 1, t40, 40, KEY);
    CHECK(n == 54 && n == HL_LINK_CMD_MAX);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK && tl == 40 && strcmp(txt, t40) == 0);
    n = hl_link_pack_command(p, 7, 2, "x", 1, KEY);
    CHECK(n == 15 && n == HL_LINK_CMD_MIN);
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK && tl == 1 && strcmp(txt, "x") == 0);
    CHECK(hl_link_pack_command(p, 7, 3, "", 0, KEY) == 0);
    CHECK(hl_link_pack_command(p, 7, 3, t40, 41, KEY) == 0);
    CHECK(hl_link_pack_command(p, 7, 3, "a\nb", 3, KEY) == 0);           /* no line end */
    CHECK(hl_link_pack_command(p, 7, 3, "a\x7f", 2, KEY) == 0);
    CHECK(hl_link_pack_command(p, 7, 3, "a\x80", 2, KEY) == 0);
    CHECK(hl_link_pack_command(p, 7, 3, " ~", 2, KEY) == 2 + 14);         /* 0x20 and 0x7e are the edges */

    /* lengths outside 15..54 and wrong type */
    n = hl_link_pack_command(p, 7, 10, "on", 2, KEY);
    CHECK(accept(&st, p, n - 1, KEY, txt, &tl) == HL_LINK_ACC_BAD_TAG);      /* 15 bytes is a valid length, but the tag no longer fits */
    CHECK(accept(&st, p, 14, KEY, txt, &tl) == HL_LINK_ACC_BAD_FORMAT);
    CHECK(accept(&st, p, 55, KEY, txt, &tl) == HL_LINK_ACC_BAD_FORMAT);
    CHECK(accept(&st, p, 0, KEY, txt, &tl) == HL_LINK_ACC_BAD_FORMAT);
    { hl_link_status_t s = { 0 }; uint8_t sb[24]; hl_link_pack_status(sb, &s); CHECK(accept(&st, sb, 24, KEY, txt, &tl) == HL_LINK_ACC_BAD_FORMAT); }
    CHECK(accept(&st, p, n, KEY, txt, &tl) == HL_LINK_ACC_OK);
    { char small[2]; hl_link_init(&st, 7);
      CHECK(hl_link_accept(&st, p, n, KEY, small, sizeof small, &tl) == HL_LINK_ACC_BAD_FORMAT && st.last_ctr == 0); }   /* output buffer too small */
    CHECK(hl_link_accept(&st, p, n, KEY, txt, 64, NULL) == HL_LINK_ACC_OK);                                            /* text_len is optional */

    /* a correctly signed packet whose text has a control byte: refused, counter still advances (the tag was good) */
    hl_link_init(&st, 7);
    memset(p, 0, sizeof p);
    p[0] = 'H'; p[1] = 2; p[2] = 7; p[6] = 4; p[10] = 'o'; p[11] = '\n';
    { uint32_t tg = hl_link_tag(p, 12, KEY); for (int i = 0; i < 4; i++) { p[12 + i] = (uint8_t)(tg >> (8 * i)); } }
    CHECK(accept(&st, p, 16, KEY, txt, &tl) == HL_LINK_ACC_BAD_TEXT && st.last_ctr == 4 && st.last_result == HL_LINK_R_REFUSED);
}

/* the tag depends on every byte of the signed part, and the key, and nothing else */
static void test_tag(void)
{
    uint8_t p[64]; size_t n = hl_link_pack_command(p, 1, 2, "song 3", 6, KEY);
    uint32_t t0 = hl_link_tag(p, n - 4, KEY);
    for (size_t i = 0; i < n - 4; i++) { uint8_t q[64]; memcpy(q, p, n); q[i] ^= 1; CHECK(hl_link_tag(q, n - 4, KEY) != t0); }
    CHECK(hl_link_tag(p, n - 4, KEY2) != t0);
    CHECK(hl_link_tag(p, n - 5, KEY) != t0);
}

static void hexout(const uint8_t *p, size_t n) { for (size_t i = 0; i < n; i++) { printf("%02x", p[i]); } }

static void vectors(void)
{
    uint8_t b[64];
    static const hl_link_status_t ss[] = {
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFFFF, 0, 0 },
        { 0xBEEF, 0x11223344u, 0x55667788u, 0x0b, 10, 100, 0xff, 0x80, 0x01, 7, 1234, 4, 65535 },
        { 1, 0xFFFFFFFFu, 1, 0x0f, 3, 55, 0, 0, 0, 2, 0, 1, 12 } };
    for (unsigned i = 0; i < sizeof ss / sizeof ss[0]; i++) { size_t n = hl_link_pack_status(b, &ss[i]); printf("status "); hexout(b, n); printf("\n"); }
    static const hl_link_event_t es[] = { { 0, 0, 1, 0, 0xFFFF }, { 0x0102, 0xCAFEF00Du, 4, 9, 1234 }, { 65535, 1, 3, 10, 5 } };
    for (unsigned i = 0; i < sizeof es / sizeof es[0]; i++) { size_t n = hl_link_pack_event(b, &es[i]); printf("event "); hexout(b, n); printf("\n"); }
    static const struct { uint32_t nonce, ctr; const char *t; } cs[] = {
        { 0xA1B2C3D4u, 1, "mode colors" }, { 0, 1, "x" }, { 0xFFFFFFFFu, 0xFFFFFFFFu, "bright 60" },
        { 12345, 77, "color ff8000" }, { 7, 1000000, "show 12" }, { 99, 3, "greet on" }, { 5, 8, "song 3" }, { 6, 9, "0123456789012345678901234567890123456789" } };
    for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        size_t tl = strlen(cs[i].t), n = hl_link_pack_command(b, cs[i].nonce, cs[i].ctr, cs[i].t, tl, KEY);
        printf("cmd %lu %lu ", (unsigned long)cs[i].nonce, (unsigned long)cs[i].ctr); hexout((const uint8_t *)cs[i].t, tl); printf(" "); hexout(b, n); printf("\n");
    }
}

/* accept vectors: node nonce 7, last_ctr 5; prints the packet and what hl_link_accept did with it */
static void accept_vectors(void)
{
    uint8_t b[64]; size_t n; char txt[64]; size_t tl;
    struct { uint32_t nonce, ctr; const char *t; const uint8_t *key; int flip; size_t cut; } cs[] = {
        { 7, 6, "on", KEY, -1, 0 }, { 7, 5, "on", KEY, -1, 0 }, { 7, 4, "on", KEY, -1, 0 }, { 7, 0xFFFFFFFFu, "mode colors", KEY, -1, 0 },
        { 8, 9, "on", KEY, -1, 0 }, { 7, 9, "on", KEY2, -1, 0 }, { 7, 9, "on", KEY, 10, 0 }, { 7, 9, "on", KEY, 3, 0 },
        { 7, 9, "on", KEY, -1, 1 }, { 7, 9, "bright 60", KEY, 80 + 3, 0 }, { 7, 100, "0123456789012345678901234567890123456789", KEY, -1, 0 },
        { 7, 100, "x", KEY, -1, 0 }, { 7, 7, " ~", KEY, -1, 0 } };
    for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        hl_link_state_t st; hl_link_init(&st, 7); st.last_ctr = 5;
        n = hl_link_pack_command(b, cs[i].nonce, cs[i].ctr, cs[i].t, strlen(cs[i].t), cs[i].key);
        if (cs[i].flip >= 0 && (size_t)cs[i].flip < n) { b[cs[i].flip] ^= 1; }
        n -= cs[i].cut;
        hl_link_acc_t r = hl_link_accept(&st, b, n, KEY, txt, sizeof txt, &tl);
        printf("acc "); hexout(b, n); printf(" %d %lu %u\n", (int)r, (unsigned long)st.last_ctr, (unsigned)st.last_result);
    }
    { uint8_t g[2] = { 'H', 3 }; hl_link_state_t st; hl_link_init(&st, 7); st.last_ctr = 5;
      hl_link_acc_t r = hl_link_accept(&st, g, 2, KEY, txt, sizeof txt, &tl); printf("acc "); hexout(g, 2); printf(" %d 5 0\n", (int)r); }
}

int main(int argc, char **argv)
{
    for (int i = 0; i < 16; i++) { KEY[i] = (uint8_t)i; }
    if (argc > 1 && strcmp(argv[1], "--vectors") == 0) { vectors(); accept_vectors(); return 0; }
    test_siphash(); test_status_event(); test_command(); test_tag();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
