/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Host tests of lightbox_logic.c: command dispatch, radar lines, the approach state machine and the link command path.
 * Build and run with host/run.sh. */
#include <stdio.h>
#include <string.h>
#include "../lightbox_logic.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct {
    unsigned tracks;
    int plays, last_n, last_sound, stops, engine_calls, events;
    uint8_t ev[16], arg[16];
    char engine_line[64];
    int engine_ok;
} mock_t;

static unsigned m_count(void *c) { return ((mock_t *)c)->tracks; }
static int m_play(void *c, unsigned n, int snd) { mock_t *m = c; m->plays++; m->last_n = (int)n; m->last_sound = snd; return 0; }
static void m_stop(void *c) { ((mock_t *)c)->stops++; }
static int m_engine(void *c, const char *line, char *reply, size_t cap)
{
    mock_t *m = c; m->engine_calls++; strncpy(m->engine_line, line, sizeof m->engine_line - 1u);
    snprintf(reply, cap, m->engine_ok ? "ok\n" : "err\n");
    return m->engine_ok ? 0 : -1;
}
static void m_event(void *c, uint8_t e, uint8_t a) { mock_t *m = c; if (m->events < 16) { m->ev[m->events] = e; m->arg[m->events] = a; } m->events++; }
static const lb_ops_t OPS = { m_count, m_play, m_stop, m_engine, m_event };

static void feed(lb_t *l, mock_t *m, const char *s) { while (*s) lb_radar_byte(l, &OPS, m, (uint8_t)*s++); }

int main(void)
{
    char r[96];
    lb_t l; mock_t m;

    /* command dispatch */
    memset(&m, 0, sizeof m); m.tracks = 5; m.engine_ok = 1; lb_init(&l);
    CHECK(l.greet == 1);
    CHECK(lb_command(&l, &OPS, &m, "song 3", r, sizeof r) == 0 && m.plays == 1 && m.last_n == 3 && m.last_sound == 1 && l.playing);
    CHECK(lb_command(&l, &OPS, &m, "show 0", r, sizeof r) == 0 && m.plays == 2 && m.last_n == 0 && m.last_sound == 0);
    CHECK(lb_command(&l, &OPS, &m, "song 5", r, sizeof r) == -1 && m.plays == 2);      /* one past the end */
    CHECK(lb_command(&l, &OPS, &m, "song", r, sizeof r) == -1);
    CHECK(lb_command(&l, &OPS, &m, "song x", r, sizeof r) == -1);
    CHECK(lb_command(&l, &OPS, &m, "song 1 2", r, sizeof r) == -1);
    CHECK(lb_command(&l, &OPS, &m, "song 123456", r, sizeof r) == -1);
    CHECK(lb_command(&l, &OPS, &m, "songs 1", r, sizeof r) == 0 && m.engine_calls == 1);   /* not a box word: the engine gets it */
    CHECK(lb_command(&l, &OPS, &m, "stop", r, sizeof r) == 0 && m.stops == 1 && !l.playing);
    CHECK(lb_command(&l, &OPS, &m, "stop now", r, sizeof r) == -1 && m.stops == 1);
    CHECK(lb_command(&l, &OPS, &m, "greet off", r, sizeof r) == 0 && l.greet == 0);
    CHECK(lb_command(&l, &OPS, &m, "greet on", r, sizeof r) == 0 && l.greet == 1);
    CHECK(lb_command(&l, &OPS, &m, "greet maybe", r, sizeof r) == -1 && l.greet == 1);
    m.engine_calls = 0;
    CHECK(lb_command(&l, &OPS, &m, "mode candy", r, sizeof r) == 0 && m.engine_calls == 1 && strcmp(m.engine_line, "mode candy") == 0);
    m.engine_ok = 0;
    CHECK(lb_command(&l, &OPS, &m, "bogus", r, sizeof r) == -1 && strcmp(r, "err\n") == 0);
    CHECK(strlen(r) < sizeof r);
    CHECK(lb_command(&l, &OPS, &m, "stop", r, 4) == 0 && strlen(r) == 3);           /* a short reply buffer is cut, not overrun */

    /* radar line parser */
    uint16_t rg = 7;
    CHECK(lb_parse_radar("A 1 250", &rg) == 1 && rg == 250);
    CHECK(lb_parse_radar("A 1", &rg) == 1 && rg == 0);
    CHECK(lb_parse_radar("A 0", &rg) == 0 && rg == 0);
    CHECK(lb_parse_radar("A 1 99999999", &rg) == -1);
    CHECK(lb_parse_radar("A 2", &rg) == -1);
    CHECK(lb_parse_radar("A 10", &rg) == -1);
    CHECK(lb_parse_radar("a 1", &rg) == -1);
    CHECK(lb_parse_radar("A 1 12x", &rg) == -1);
    CHECK(lb_parse_radar("", &rg) == -1);

    /* approach: greet on plays the next track and cycles; the event goes out once */
    memset(&m, 0, sizeof m); m.tracks = 3; m.engine_ok = 1; lb_init(&l);
    feed(&l, &m, "A 1 180\r\n");
    CHECK(l.near && l.range_cm == 180 && m.plays == 1 && m.last_n == 0 && m.last_sound == 1 && m.events == 1 && m.ev[0] == 1);
    feed(&l, &m, "A 1 170\nA 1 160\n");                                              /* still near: no new approach */
    CHECK(m.plays == 1 && m.events == 1 && l.range_cm == 160);
    lb_song_ended(&l, &OPS, &m, 0);
    CHECK(!l.playing && m.events == 2 && m.ev[1] == 4 && m.arg[1] == 0);
    feed(&l, &m, "A 1 150\n");                                                       /* still near after the song: no replay */
    CHECK(m.plays == 1);
    feed(&l, &m, "A 0\n");
    CHECK(!l.near && m.events == 3 && m.ev[2] == 2);
    feed(&l, &m, "A 0\n");                                                           /* gone again: no second event */
    CHECK(m.events == 3);
    feed(&l, &m, "A 1 90\n");
    CHECK(m.plays == 2 && m.last_n == 1);                                            /* the next track */
    lb_song_ended(&l, &OPS, &m, 1); feed(&l, &m, "A 0\nA 1\n");
    CHECK(m.plays == 3 && m.last_n == 2);
    lb_song_ended(&l, &OPS, &m, 2); feed(&l, &m, "A 0\nA 1\n");
    CHECK(m.plays == 4 && m.last_n == 0);                                            /* wraps */

    /* approach with greet off: event only; with a song already playing: event only */
    memset(&m, 0, sizeof m); m.tracks = 3; lb_init(&l); l.greet = 0;
    feed(&l, &m, "A 1 100\n");
    CHECK(m.plays == 0 && m.events == 1 && l.near);
    memset(&m, 0, sizeof m); m.tracks = 3; lb_init(&l);
    lb_command(&l, &OPS, &m, "song 2", r, sizeof r);
    feed(&l, &m, "A 1 100\n");
    CHECK(m.plays == 1 && m.events == 1);                                            /* the command's song keeps playing */
    memset(&m, 0, sizeof m); m.tracks = 0; lb_init(&l);
    feed(&l, &m, "A 1 100\n");
    CHECK(m.plays == 0 && m.events == 1);                                            /* no tracks */

    /* radar noise and long lines */
    memset(&m, 0, sizeof m); m.tracks = 3; lb_init(&l);
    feed(&l, &m, "garbage\n\n\r\nA 1 5 5\nA 1 123456789012345678901234567890\nA 1 100");
    CHECK(m.events == 0 && !l.near);
    feed(&l, &m, "\n");
    CHECK(l.near && m.plays == 1);
    feed(&l, &m, "A 0 and some more text that is far beyond the line limit\n");
    CHECK(l.near);                                                                   /* the long line was dropped whole */
    feed(&l, &m, "A 0\n");
    CHECK(!l.near);

    /* the link command path */
    {
        static const uint8_t key[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
        hl_link_state_t st; uint8_t pkt[HL_LINK_CMD_MAX]; size_t n;
        memset(&m, 0, sizeof m); m.tracks = 4; m.engine_ok = 1; lb_init(&l); hl_link_init(&st, 0xA1B2C3D4u);
        n = hl_link_pack_command(pkt, 0xA1B2C3D4u, 1, "song 2", 6, key);
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_OK && m.plays == 1 && m.last_n == 2 && st.last_ctr == 1 && st.last_result == HL_LINK_R_OK);
        n = hl_link_pack_command(pkt, 0xA1B2C3D4u, 2, "song 9", 6, key);
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_OK && m.plays == 1 && st.last_ctr == 2 && st.last_result == HL_LINK_R_REFUSED);
        n = hl_link_pack_command(pkt, 0xA1B2C3D4u, 3, "greet off", 9, key);
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_OK && l.greet == 0 && st.last_result == HL_LINK_R_OK);
        n = hl_link_pack_command(pkt, 0xA1B2C3D4u, 4, "mode snow", 9, key);
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_OK && m.engine_calls == 1 && strcmp(m.engine_line, "mode snow") == 0);
        m.engine_ok = 0;
        n = hl_link_pack_command(pkt, 0xA1B2C3D4u, 5, "bogus", 5, key);
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_OK && st.last_result == HL_LINK_R_REFUSED);
        m.engine_ok = 1;
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_OLD_CTR && m.engine_calls == 2);       /* replay: nothing runs */
        pkt[12] ^= 1u;
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_BAD_TAG && m.engine_calls == 2);
        n = hl_link_pack_command(pkt, 0x11111111u, 9, "stop", 4, key);
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_WRONG_NONCE && m.stops == 0);
        n = hl_link_pack_command(pkt, 0xA1B2C3D4u, 10, "stop", 4, key);
        CHECK(lb_link_packet(&l, &OPS, &m, &st, key, pkt, n) == HL_LINK_ACC_OK && m.stops == 1 && !l.playing);
    }

    printf("%d checks, %d failed\n", checks, fails);
    if (fails) return 1;
    printf("OK\n");
    return 0;
}
