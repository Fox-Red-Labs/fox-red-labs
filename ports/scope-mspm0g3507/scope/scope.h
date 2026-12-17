/* SPDX-License-Identifier: BSD-3-Clause */
/* scope: trigger logic, window extraction, decimation and framed output for a sample ring that something else fills
 * (on the LP-MSPM0G3507 a DMA channel fed by the ADC). Plain C99, no chip code, no libc calls, no floating point.
 *
 * The producer owns the ring. It writes whole frames (one sample of every channel, channels interleaved) at ring index
 * (n mod cap) and tells scope how many frames it has written in all (a 32-bit count that only grows). scope never writes the ring.
 *
 *   scope_init(&s, ring, cap, nch, bits)         cap = frames in the ring, a power of two; ring holds cap * nch words
 *   scope_arm(&s, written, &cfg)                 start looking for a trigger from frame `written` on
 *   state = scope_scan(&s, written)              call as often as you like with the producer's current count
 *   when state == SCOPE_DONE: the window is  scope_window_start(&s)  for  scope_window_len(&s)  frames;
 *   scope_window_valid(&s, written_now) says the producer has not yet overwritten any of it.
 *   scope_send_capture(...)                      writes a descriptor frame and data frames, with a CRC, through a caller's put function
 *
 * Trigger: channel `ch` crosses `level` upwards (SCOPE_RISING) or downwards (SCOPE_FALLING). To count, the signal must have been
 * on the other side of the level by at least `hyst` counts since the last trigger or since arming (hysteresis, so noise at the level does
 * not trigger twice), and `pre` frames must have been written after arming (so the pre-trigger part of the window is real data).
 * The trigger frame is the first frame at or past the level. Its position inside the window is `pre`.
 * `frac_q8` is where the level lies between the frame before it and the trigger frame, in 1/256 of a sample (linear interpolation),
 * so the trigger time is known to better than a sample.
 *
 * Wire format (little-endian), the same header as the C2000 scope port of this repository:
 *   0 A5, 1 5A, 2..3 seq, 4 nch, 5 nsamp (frames in this frame), 6 wps (always 1: 16-bit words), 7 flags, 8..11 idx (first frame number), 12..13 drops,
 *   14.. payload (nsamp * nch words, low byte first), then CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection) over bytes 2 .. end of payload.
 *   Descriptor frame (flags DESC, nsamp 0): payload = nch type codes (SCOPE_T_U16), mode (1 = triggered), decim lo, hi, trigger index lo, hi
 *   (the same layout as the C2000 port), then this port's extension: rate_hz (4 bytes), bits, frac_q8, window frames lo, hi, trigger channel, edge. */
#ifndef SCOPE_H
#define SCOPE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOPE_MAX_CH      4u
#define SCOPE_SYNC0       0xA5u
#define SCOPE_SYNC1       0x5Au
#define SCOPE_HDR_BYTES   14u
#define SCOPE_CRC_BYTES   2u
#define SCOPE_T_U16       1u
#define SCOPE_F_DESC      1u
#define SCOPE_F_TRIG      2u
#define SCOPE_F_LAST      8u
#define SCOPE_RISING      0u
#define SCOPE_FALLING     1u
#define SCOPE_IDLE        0u
#define SCOPE_ARMED       2u
#define SCOPE_POST        3u
#define SCOPE_DONE        4u
#define SCOPE_SEND_WORDS  120u   /* words of payload in one frame that scope_send_capture builds */
#define SCOPE_FRAME_MAX   (SCOPE_HDR_BYTES + 2u * SCOPE_SEND_WORDS + SCOPE_CRC_BYTES)

typedef struct {
    uint8_t  ch;        /* channel the trigger watches */
    uint8_t  edge;      /* SCOPE_RISING or SCOPE_FALLING */
    uint16_t level;     /* in ADC counts */
    uint16_t hyst;      /* counts the signal must retreat from the level before a trigger can fire again */
    uint32_t pre;       /* frames kept before the trigger frame */
    uint32_t post;      /* frames kept from the trigger frame on (the trigger frame is the first of them) */
} scope_cfg_t;

typedef struct {
    const uint16_t *ring;
    uint32_t cap, mask;          /* frames in the ring, cap - 1 */
    uint8_t  nch, bits;
    scope_cfg_t cfg;
    uint8_t  state, below;       /* below: the signal has been on the far side of the level */
    uint32_t armed_at;           /* frame count when armed */
    uint32_t scanned;            /* frames looked at so far (absolute count) */
    uint32_t trig_frame;         /* absolute number of the trigger frame */
    uint8_t  frac_q8;            /* interpolated crossing, 1/256 sample after the frame before the trigger frame */
    uint16_t prev;               /* trigger channel value of frame scanned - 1 */
    uint32_t overruns;           /* times scope_scan found the producer more than cap - 1 frames ahead (frames skipped) */
} scope_t;

/* returns 0, or -1 when cap is not a power of two, nch is 0 or above SCOPE_MAX_CH */
int      scope_init(scope_t *s, const uint16_t *ring, uint32_t cap, uint8_t nch, uint8_t bits);
/* returns 0, or -1 when pre + post does not fit the ring or the channel does not exist */
int      scope_arm(scope_t *s, uint32_t written, const scope_cfg_t *cfg);
uint8_t  scope_scan(scope_t *s, uint32_t written);
uint32_t scope_window_start(const scope_t *s);   /* absolute frame number of the first frame of the window */
uint32_t scope_window_len(const scope_t *s);     /* pre + post */
int      scope_window_valid(const scope_t *s, uint32_t written_now);  /* 1 when no frame of the window has been overwritten */
uint16_t scope_get(const scope_t *s, uint32_t frame, uint8_t ch);    /* value of channel ch in absolute frame number `frame` */

/* boxcar decimation of `k` frames into one, per channel, rounded to nearest. Frames come from the ring starting at absolute `first`;
 * writes nout = nframes / k frames of nch words to out. k = 1 copies. */
uint32_t scope_decimate(const scope_t *s, uint32_t first, uint32_t nframes, uint16_t k, uint16_t *out);

uint16_t scope_crc16(const uint8_t *p, size_t n);
/* builds one data frame in out (needs 14 + 2 * nsamp * nch + 2 bytes), returns its length. words = nsamp * nch values. */
size_t   scope_pack_frame(uint8_t *out, uint16_t seq, uint8_t nch, uint8_t nsamp, uint8_t flags, uint32_t idx, uint16_t drops, const uint16_t *words);
size_t   scope_pack_desc(uint8_t *out, uint16_t seq, uint8_t nch, uint8_t bits, uint16_t decim, uint16_t trig_index, uint8_t frac_q8,
                         uint32_t rate_hz, uint16_t window_frames, uint8_t trig_ch, uint8_t edge);

typedef int (*scope_put_fn)(void *ctx, const uint8_t *p, size_t n);
/* sends the descriptor and then the window in data frames (the last has SCOPE_F_LAST). decim >= 1 averages k frames into one.
 * rate_hz is the sample rate of one channel before decimation, as the caller measured it. *seq is advanced. Returns frames sent, or -1 when put fails. */
int      scope_send_capture(const scope_t *s, uint16_t decim, uint32_t rate_hz, uint16_t drops, uint16_t *seq, scope_put_fn put, void *ctx);

#ifdef __cplusplus
}
#endif
#endif
