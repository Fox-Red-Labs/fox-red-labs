/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * Light box logic that needs no hardware: command dispatch (the box's own lines and the engine's), the radar line
 * reader and the approach state machine. The board code gives it a table of operations (play a song, run a light show,
 * stop, hand a line to the light engine, report an event). The host test in host/ runs it with plain cc.
 *
 * Radar line format (one text line, 115200 8N1, LF or CR LF):
 *   A 1 <range_cm>   someone is near; range in whole centimeters (the number may be left out)
 *   A 0              nobody is near
 * The radar may repeat the near line every frame. Only the change from gone to near counts as an approach, and only
 * the change from near to gone counts as a departure. Any other line is ignored.
 */
#ifndef LIGHTBOX_LOGIC_H
#define LIGHTBOX_LOGIC_H
#include <stddef.h>
#include <stdint.h>
#include "hl_link.h"

#define LB_LINE_MAX 24u

typedef struct {
    unsigned (*song_count)(void *ctx);                                   /* tracks that `song <n>` may name: 0 to count-1 */
    int (*play)(void *ctx, unsigned n, int with_sound);                  /* 0 ok, -1 refused; starts song n or, without sound, light show n */
    void (*stop)(void *ctx);                                             /* stop the song or show and go back to the mode */
    int (*engine)(void *ctx, const char *line, char *reply, size_t cap); /* the light engine's command line: 0 understood, -1 not */
    void (*event)(void *ctx, uint8_t event, uint8_t arg);                /* link event code (PROTOCOL.md type 3) */
} lb_ops_t;

typedef struct {
    uint8_t greet;          /* 1: an approach plays a song */
    uint8_t near;           /* 1 while the radar says someone is near */
    uint8_t playing;        /* 1 while a song or show runs (the board tells us with lb_song_ended and by play/stop) */
    uint8_t next;           /* next track an approach plays */
    uint16_t range_cm;      /* last range reported, 0 when none */
    uint8_t len;
    char line[LB_LINE_MAX + 1u];
} lb_t;

void lb_init(lb_t *l);

/* Run one command text (no line end). Box lines: `song <n>`, `stop`, `show <n>`, `greet on|off`. Anything else goes to ops->engine.
 * Writes a short reply ending in a newline. Returns 0 when understood and done, -1 when refused. */
int lb_command(lb_t *l, const lb_ops_t *ops, void *ctx, const char *text, char *reply, size_t cap);

/* Feed one byte from the radar UART. Returns 1 when it completed a line that changed the near state. */
int lb_radar_byte(lb_t *l, const lb_ops_t *ops, void *ctx, uint8_t c);

/* The board calls this when the song it started has ended (the track number is the one that played). */
void lb_song_ended(lb_t *l, const lb_ops_t *ops, void *ctx, uint8_t track);

/* One received radio packet that may be a command. Checks it with hl_link_accept (format, tag, nonce, counter, text); when accepted it
 * runs the text through lb_command and, if the command is refused, sets st->last_result to HL_LINK_R_REFUSED. Returns the accept code.
 * The caller sends a status after HL_LINK_ACC_OK and HL_LINK_ACC_BAD_TEXT (the counter moved) and after BAD_TAG and OLD_CTR (last_result moved). */
hl_link_acc_t lb_link_packet(lb_t *l, const lb_ops_t *ops, void *ctx, hl_link_state_t *st, const uint8_t key[HL_LINK_KEY_LEN],
                             const uint8_t *p, size_t n);

/* Parse one radar line. Returns 1 near (range_cm filled, 0 when absent), 0 gone, -1 not a radar line. */
int lb_parse_radar(const char *line, uint16_t *range_cm);
#endif
