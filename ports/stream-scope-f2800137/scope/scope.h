/* SPDX-License-Identifier: BSD-3-Clause */
/* scope: capture variables from a fast interrupt and stream them as framed binary data.
 *
 * Built for a C28x (char is 16 bits) and for a host C compiler: it uses only uint16_t, int16_t, uint32_t,
 * int32_t and float, never char. A "byte" on the wire is a uint16_t that holds a value 0..255.
 *
 * Roles
 *   interrupt:  scope_sample()   one short call per interrupt; reads every channel, writes one record to a ring
 *   main loop:  scope_drain()    packs frames and hands the bytes to scope_uart_write(); never blocks
 *   control:    scope_start / scope_arm / scope_stop, from the main loop (they use the critical section)
 *
 * The caller supplies two functions (declared at the end of this file): the UART write and the critical section.
 *
 * Frame, bytes in this order (all integers little-endian):
 *   0   0xA5            sync
 *   1   0x5A            sync
 *   2   seq lo, 3 seq hi   16-bit counter, +1 for every frame sent (data, descriptor and user frames)
 *   4   nch             channels
 *   5   nsamp           samples in this frame (for a user frame: number of 16-bit words in the payload)
 *   6   wps             16-bit words per sample (a 32-bit channel is 2 words)
 *   7   flags           SCOPE_F_*
 *   8..11  idx          number of the first sample in this frame (counts the samples that reached the ring)
 *   12,13  drops        samples the interrupt could not store because the ring was full (16-bit, wraps)
 *   14..   payload      nsamp * wps words, each as low byte then high byte, channels in the order added
 *   end    crc lo, crc hi   CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection) over bytes 2 .. end of payload
 * Descriptor frame (flags SCOPE_F_DESC, nsamp 0): payload bytes are the nch channel type codes (SCOPE_T_*),
 *   then mode (0 free run, 1 triggered), decim lo, decim hi, trigger index lo, trigger index hi
 *   (trigger index = position of the trigger sample inside the captured window; 0 in free run).
 */
#ifndef SCOPE_H
#define SCOPE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOPE_MAX_CH      8u
#define SCOPE_USER_MAX    32u     /* most words in one user frame */
#define SCOPE_SYNC0       0xA5u
#define SCOPE_SYNC1       0x5Au
#define SCOPE_HDR_BYTES   14u
#define SCOPE_CRC_BYTES   2u

/* channel types (value on the wire in a descriptor frame) */
#define SCOPE_T_U16 1u
#define SCOPE_T_S16 2u
#define SCOPE_T_U32 3u
#define SCOPE_T_S32 4u
#define SCOPE_T_F32 5u

/* frame flags */
#define SCOPE_F_DESC  1u    /* descriptor frame */
#define SCOPE_F_TRIG  2u    /* data frame of a triggered capture */
#define SCOPE_F_USER  4u    /* user frame: payload words supplied by the caller */
#define SCOPE_F_LAST  8u    /* last data frame of a triggered capture */

/* run state */
#define SCOPE_IDLE   0u
#define SCOPE_RUN    1u     /* free run */
#define SCOPE_ARMED  2u     /* triggered: waiting for the level crossing, keeping pre-trigger samples */
#define SCOPE_POST   3u     /* triggered: crossing seen, collecting post-trigger samples */
#define SCOPE_DONE   4u     /* triggered: capture complete, waiting to be drained */

#define SCOPE_EDGE_RISING  0u
#define SCOPE_EDGE_FALLING 1u

typedef struct {
    const volatile uint16_t *ptr;   /* address of the variable (1 or 2 words) */
    uint16_t type;                  /* SCOPE_T_* */
    uint16_t words;                 /* 1 or 2 */
} scope_chan_t;

typedef struct {
    /* The fields the interrupt touches come first, inside the first 64 words of the struct (the C28x has a short
     * addressing form for those; README, "What the interrupt costs", gives the measured effect). */
    volatile uint16_t state;                /* SCOPE_* */
    volatile uint16_t skip;                 /* calls to skip before the next one that samples */
    volatile uint16_t w;                    /* write position, in words */
    volatile uint16_t r;                    /* read position, in words (the main loop writes it) */
    volatile uint16_t drops;                /* samples the interrupt could not store because the ring was full */
    uint16_t wps, cap, decim, mode;         /* words per sample; ring words in use (multiple of wps); decimation; 0 free run, 1 triggered */
    uint16_t cap_samples, filled;           /* triggered: ring size in samples, samples held */
    uint16_t post_left, post, have_prev;
    uint16_t trig_ch, trig_edge, pre;
    uint16_t *ring;
    int32_t  trig_level_i; float trig_level_f;
    int32_t  prev_i; float prev_f;
    const volatile uint16_t *wp[2u * SCOPE_MAX_CH];   /* one pointer per word to copy, in channel order */
    /* the rest is configuration and main-loop state */
    scope_chan_t ch[SCOPE_MAX_CH];
    uint16_t nch;
    uint16_t ring_words;
    uint16_t *tx; uint16_t txcap;           /* frame staging buffer, one byte per word */
    uint16_t fr_samples;                    /* samples per data frame */
    uint16_t remain;                        /* triggered mode: samples still to send from a finished capture */
    uint16_t trig_idx;                      /* trigger sample position inside the captured window */
    uint16_t user[SCOPE_USER_MAX], user_n;  /* a queued user frame, sent at the next frame boundary */
    uint16_t seq, tx_n, tx_i, desc_due, frames_since_desc, flush, rearm, last_pending;
    uint32_t tx_idx;
    uint32_t frames_sent;
} scope_t;

/* One-time set-up. ring and tx are storage the caller owns. */
void scope_init(scope_t *s, uint16_t *ring, uint16_t ring_words, uint16_t *tx, uint16_t tx_words);
/* Add a channel before scope_start/scope_arm. p points at a 16-bit or 32-bit variable. Returns 0 on success. */
int  scope_add(scope_t *s, const volatile void *p, uint16_t type);
/* Free run: store one sample in every decim calls and stream them. */
void scope_start(scope_t *s, uint16_t decim);
/* Triggered capture: keep the last pre samples; when channel trig_ch crosses level in the given direction,
 * keep post more samples, then send pre + 1 + post samples. The level test starts only after pre samples have been stored since
 * the call (and, with rearm, since the previous capture was sent), so every capture holds exactly pre samples before the trigger.
 * rearm != 0 arms again after the capture is sent.
 * Returns 0 on success, nonzero when pre + 1 + post does not fit in the ring. */
int  scope_arm_i32(scope_t *s, uint16_t decim, uint16_t trig_ch, int32_t level, uint16_t edge, uint16_t pre, uint16_t post, uint16_t rearm);
int  scope_arm_f32(scope_t *s, uint16_t decim, uint16_t trig_ch, float level, uint16_t edge, uint16_t pre, uint16_t post, uint16_t rearm);
/* Stop storing; samples already in the ring are still sent (free run) by scope_drain. */
void scope_stop(scope_t *s);

/* Interrupt: call once per interrupt. The inline part only counts down the decimation; scope_sample_work() runs
 * when a sample is due. */
void scope_sample_work(scope_t *s);
static inline void scope_sample(scope_t *s)
{
    if (s->skip != 0u) { s->skip--; return; }
    scope_sample_work(s);
}

/* Main loop: call repeatedly. Returns nonzero while bytes are staged or samples are waiting. */
uint16_t scope_drain(scope_t *s);

/* Queue one user frame of nwords (at most SCOPE_USER_MAX) 16-bit words, flags SCOPE_F_USER. It goes out before the next data frame.
 * Returns 1 if queued, 0 if the previous one has not gone out yet or nwords is too large. */
uint16_t scope_send_user(scope_t *s, const uint16_t *words, uint16_t nwords);

/* Samples waiting in the ring (free run). */
uint16_t scope_pending(const scope_t *s);

/* Frame packing functions, exported so the host test can drive them. Return the number of bytes written to out (one byte per word). */
uint16_t scope_crc16(const uint16_t *bytes, uint16_t n);
uint16_t scope_pack_frame(uint16_t *out, uint16_t seq, uint16_t nch, uint16_t nsamp, uint16_t wps, uint16_t flags,
                          uint32_t idx, uint16_t drops, const uint16_t *payload_words, uint16_t payload_nwords);

/* ---- supplied by the caller (see board/main.c) ---- */
/* Hand n bytes (one per uint16_t, value 0..255) to the UART. Never block. Return how many were taken, 0..n. */
extern uint16_t scope_uart_write(const uint16_t *bytes, uint16_t n);
/* Disable interrupts and return the previous state; scope_cs_exit restores it. */
extern uint16_t scope_cs_enter(void);
extern void     scope_cs_exit(uint16_t saved);

#ifdef __cplusplus
}
#endif
#endif
