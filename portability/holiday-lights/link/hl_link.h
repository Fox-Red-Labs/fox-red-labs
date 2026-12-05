/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Holiday lights link: pack and parse the packets of link/PROTOCOL.md, SipHash-2-4, and the node's command check.
 * Portable C99: no drivers, no malloc, no globals. All multi-byte fields are little endian. */
#ifndef HL_LINK_H
#define HL_LINK_H
#include <stddef.h>
#include <stdint.h>

#define HL_LINK_KEY_LEN      16u
#define HL_LINK_TAG_LEN      4u
#define HL_LINK_MAGIC        0x48u          /* 'H' */
#define HL_LINK_T_STATUS     1u
#define HL_LINK_T_COMMAND    2u
#define HL_LINK_T_EVENT      3u
#define HL_LINK_STATUS_LEN   24u
#define HL_LINK_EVENT_LEN    12u
#define HL_LINK_CMD_HDR      10u            /* 'H', 2, nonce(4), ctr(4) */
#define HL_LINK_TEXT_MIN     1u
#define HL_LINK_TEXT_MAX     40u
#define HL_LINK_CMD_MIN      (HL_LINK_CMD_HDR + HL_LINK_TEXT_MIN + HL_LINK_TAG_LEN)   /* 15 */
#define HL_LINK_CMD_MAX      (HL_LINK_CMD_HDR + HL_LINK_TEXT_MAX + HL_LINK_TAG_LEN)   /* 54 */

/* status flags (byte 12) */
#define HL_LINK_F_ON         0x01u
#define HL_LINK_F_PLAYING    0x02u
#define HL_LINK_F_NEAR       0x04u
#define HL_LINK_F_COLOR      0x08u
#define HL_LINK_F_GREET      0x10u
/* last_result (byte 21) */
#define HL_LINK_R_NONE       0u
#define HL_LINK_R_OK         1u
#define HL_LINK_R_REFUSED    2u             /* text refused by the engine; set by the node, not by hl_link_accept */
#define HL_LINK_R_BAD_TAG    3u
#define HL_LINK_R_OLD_CTR    4u
/* event codes */
#define HL_LINK_E_NEAR       1u
#define HL_LINK_E_LEFT       2u
#define HL_LINK_E_BUTTON     3u
#define HL_LINK_E_SONG_END   4u

typedef struct {
    uint16_t seq; uint32_t nonce; uint32_t last_ctr;
    uint8_t flags, mode, bright, r, g, b, song;
    uint16_t lux;                           /* 0xFFFF: no sensor */
    uint8_t last_result;
    uint16_t uptime_min;
} hl_link_status_t;

typedef struct {
    uint16_t seq; uint32_t nonce;
    uint8_t event, arg;
    uint16_t lux;
} hl_link_event_t;

/* SipHash-2-4, 128-bit key, 64-bit result (published reference algorithm). */
uint64_t hl_siphash24(const uint8_t key[HL_LINK_KEY_LEN], const uint8_t *p, size_t n);

/* Pack a status / event. Return the packet length (24 / 12). Buffer must hold that many bytes. */
size_t hl_link_pack_status(uint8_t *out, const hl_link_status_t *s);
size_t hl_link_pack_event(uint8_t *out, const hl_link_event_t *e);

/* Parse. Return 0 on success, -1 when the length is wrong or bytes 0/1 are not 'H' and the type. Inputs are not modified. */
int hl_link_parse_status(hl_link_status_t *s, const uint8_t *p, size_t n);
int hl_link_parse_event(hl_link_event_t *e, const uint8_t *p, size_t n);

/* Packet type of a received packet: 1, 2, 3, or 0 when it does not start with 'H' or is too short. */
unsigned hl_link_type(const uint8_t *p, size_t n);

/* Gateway side: build a command packet. text is 1..40 bytes, printable ASCII (0x20..0x7E). Returns the packet length (15..54),
 * or 0 when the text length is out of range or holds a byte outside 0x20..0x7E. out needs HL_LINK_CMD_MAX bytes. */
size_t hl_link_pack_command(uint8_t *out, uint32_t nonce, uint32_t ctr, const char *text, size_t text_len, const uint8_t key[HL_LINK_KEY_LEN]);

/* The 4-byte tag over bytes 0 .. n-1 of a command packet minus its tag: tag = low 4 bytes (little endian) of the SipHash. */
uint32_t hl_link_tag(const uint8_t *p, size_t n_without_tag, const uint8_t key[HL_LINK_KEY_LEN]);

/* Node side. One per power-on. Zero last_ctr means no command accepted yet; a first counter of 0 is therefore refused. */
typedef struct { uint32_t nonce; uint32_t last_ctr; uint8_t last_result; } hl_link_state_t;

/* Set the nonce (drawn at random by the caller at power-on), last_ctr 0, last_result 0. */
void hl_link_init(hl_link_state_t *st, uint32_t nonce);

typedef enum {
    HL_LINK_ACC_OK = 0,        /* accepted: last_ctr advanced, text/text_len filled */
    HL_LINK_ACC_BAD_FORMAT,    /* not a command packet or wrong length: no state change */
    HL_LINK_ACC_BAD_TAG,       /* tag mismatch (checked first, constant time): last_result = 3 */
    HL_LINK_ACC_WRONG_NONCE,   /* tag good, nonce is not ours: no state change (it may be for another box) */
    HL_LINK_ACC_OLD_CTR,       /* tag and nonce good, ctr <= last_ctr: last_result = 4 */
    HL_LINK_ACC_BAD_TEXT       /* tag, nonce, ctr good but text has a byte outside 0x20..0x7E: counter still advances, last_result = 2 */
} hl_link_acc_t;

/* Check a received command. On OK (and only then) text is a NUL-terminated copy (text_cap >= 41) and *text_len its length.
 * Order of checks: format, tag, nonce, counter, text. On OK sets last_result = HL_LINK_R_OK; the node sets HL_LINK_R_REFUSED
 * itself if the engine refuses the text. Copy st->last_ctr and st->last_result into the next status. */
hl_link_acc_t hl_link_accept(hl_link_state_t *st, const uint8_t *p, size_t n, const uint8_t key[HL_LINK_KEY_LEN],
                             char *text, size_t text_cap, size_t *text_len);

#endif
