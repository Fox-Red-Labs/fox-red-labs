/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause. */
#include <string.h>
#include "lightbox_logic.h"

/* link event codes of link/PROTOCOL.md, type 3 */
#define EV_NEAR 1u
#define EV_LEFT 2u
#define EV_SONG_END 4u

void lb_init(lb_t *l)
{
    memset(l, 0, sizeof *l);
    l->greet = 1;
}

static void put(char *r, size_t cap, const char *s)
{
    size_t i = 0;
    if (!cap) return;
    while (s[i] && i + 1u < cap) { r[i] = s[i]; i++; }
    r[i] = 0;
}

/* a whole decimal number and nothing else; returns 1 on success */
static int number(const char *s, unsigned *v)
{
    unsigned n = 0, d = 0;
    while (*s == ' ') s++;
    while (*s >= '0' && *s <= '9') { n = n * 10u + (unsigned)(*s++ - '0'); if (++d > 5u) return 0; }
    while (*s == ' ') s++;
    if (!d || *s) return 0;
    *v = n;
    return 1;
}

static int word(const char *text, const char *w, const char **rest)
{
    size_t n = strlen(w);
    if (strncmp(text, w, n) != 0 || (text[n] != 0 && text[n] != ' ')) return 0;
    *rest = text + n;
    return 1;
}

int lb_command(lb_t *l, const lb_ops_t *ops, void *ctx, const char *text, char *reply, size_t cap)
{
    const char *a;
    unsigned n;
    if (word(text, "song", &a) || word(text, "show", &a)) {
        int sound = text[1] == 'o';   /* "song" has an o in the second place, "show" an h */
        if (!number(a, &n) || n >= ops->song_count(ctx) || ops->play(ctx, n, sound) != 0) { put(reply, cap, "err: no such track\n"); return -1; }
        l->playing = 1;
        put(reply, cap, sound ? "ok song\n" : "ok show\n");
        return 0;
    }
    if (word(text, "stop", &a)) {
        while (*a == ' ') a++;
        if (*a) { put(reply, cap, "err: stop takes nothing\n"); return -1; }
        ops->stop(ctx);
        l->playing = 0;
        put(reply, cap, "ok stop\n");
        return 0;
    }
    if (word(text, "greet", &a)) {
        while (*a == ' ') a++;
        if (strcmp(a, "on") == 0) l->greet = 1;
        else if (strcmp(a, "off") == 0) l->greet = 0;
        else { put(reply, cap, "err: greet on or off\n"); return -1; }
        put(reply, cap, l->greet ? "ok greet on\n" : "ok greet off\n");
        return 0;
    }
    return ops->engine(ctx, text, reply, cap);
}

int lb_parse_radar(const char *s, uint16_t *range_cm)
{
    unsigned v = 0, d = 0;
    if (s[0] != 'A' || s[1] != ' ') return -1;
    s += 2;
    if (*s == '0' && (s[1] == 0 || s[1] == ' ')) { *range_cm = 0; return 0; }
    if (*s != '1' || (s[1] != 0 && s[1] != ' ')) return -1;
    s++;
    while (*s == ' ') s++;
    while (*s >= '0' && *s <= '9') { v = v * 10u + (unsigned)(*s++ - '0'); if (++d > 5u) return -1; }
    if (*s) return -1;
    *range_cm = (uint16_t)(v > 65535u ? 65535u : v);
    return 1;
}

static void approach(lb_t *l, const lb_ops_t *ops, void *ctx)
{
    ops->event(ctx, EV_NEAR, 0);
    if (!l->greet || l->playing) return;
    unsigned n = ops->song_count(ctx);
    if (!n) return;
    if (l->next >= n) l->next = 0;
    if (ops->play(ctx, l->next, 1) == 0) { l->playing = 1; l->next = (uint8_t)((l->next + 1u) % n); }
}

int lb_radar_byte(lb_t *l, const lb_ops_t *ops, void *ctx, uint8_t c)
{
    if (c == '\r' || c == '\n') {
        int changed = 0;
        if (l->len && l->len <= LB_LINE_MAX) {
            uint16_t r = 0;
            l->line[l->len] = 0;
            int v = lb_parse_radar(l->line, &r);
            if (v == 1) { l->range_cm = r; if (!l->near) { l->near = 1; changed = 1; approach(l, ops, ctx); } }
            else if (v == 0) { l->range_cm = 0; if (l->near) { l->near = 0; changed = 1; ops->event(ctx, EV_LEFT, 0); } }
        }
        l->len = 0;
        return changed;
    }
    if (l->len < LB_LINE_MAX) l->line[l->len++] = (char)c;
    else l->len = LB_LINE_MAX + 1u;   /* too long: the whole line is dropped at its end */
    return 0;
}

void lb_song_ended(lb_t *l, const lb_ops_t *ops, void *ctx, uint8_t track)
{
    l->playing = 0;
    ops->event(ctx, EV_SONG_END, track);
}

hl_link_acc_t lb_link_packet(lb_t *l, const lb_ops_t *ops, void *ctx, hl_link_state_t *st, const uint8_t key[HL_LINK_KEY_LEN],
                             const uint8_t *p, size_t n)
{
    char text[HL_LINK_TEXT_MAX + 1u + 7u], reply[96];
    size_t len = 0;
    hl_link_acc_t a = hl_link_accept(st, p, n, key, text, sizeof text, &len);
    if (a == HL_LINK_ACC_OK && lb_command(l, ops, ctx, text, reply, sizeof reply) != 0) st->last_result = HL_LINK_R_REFUSED;
    return a;
}
