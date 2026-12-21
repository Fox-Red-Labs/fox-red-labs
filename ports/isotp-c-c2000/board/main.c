/*
 * isotp-c (ISO 15765-2) on the LAUNCHXL-F2800137: two links in one RAM image, DCAN in internal loopback, 1 Mbit/s, 11-bit identifiers.
 *   link A sends on 0x7A0 and listens on 0x7B0; link B the other way round.
 * The checks look at the raw bytes of the frames as well as at what the links deliver: two links built with the same wrong
 * frame layout understand each other, so a loopback transfer alone proves nothing about another node.
 * RAM is 36 kB, so there are two 4,095-octet buffers and no more. The payload is generated into B's idle receive buffer, isotp_send
 * copies it to A's send buffer, and after the transfer isotp_receive copies B's data back into A's idle send buffer for the compare.
 */
#include <stdint.h>
#include <string.h>
#include "hw.h"
#include "isotp.h"

#define ID_A 0x7A0UL
#define ID_B 0x7B0UL
#define BIG 4095U
#define SMALLBUF 128U
#define CYC_PER_US 120UL

volatile uint8_t g_isotp_bs = 8;
volatile uint8_t g_isotp_stmin = 0;

/* ---- console */
static void ps(const char *s) { while (*s) { if (*s == '\n') hw_putc('\r'); hw_putc(*s++); } }
static void pu(unsigned long v) { char b[11]; int i = 10; b[10] = 0; do { b[--i] = (char)('0' + v % 10UL); v /= 10UL; } while (v); ps(b + i); }
static void pd(long v) { if (v < 0) { hw_putc('-'); v = -v; } pu((unsigned long)v); }
static void px(unsigned v) { static const char h[] = "0123456789ABCDEF"; hw_putc(h[(v >> 4) & 15U]); hw_putc(h[v & 15U]); }
static unsigned gPass, gFail;
static void check(int ok, const char *name) { if (ok) gPass++; else gFail++; ps(ok ? "ok   " : "FAIL "); ps(name); ps(": "); }
static void kv(const char *k, long v) { ps(k); hw_putc('='); pd(v); hw_putc(' '); }

/* ---- time: CPU timer 1 counts cycles and wraps after 35.8 s, so it is folded into microseconds often */
static unsigned long tLast, usRem, gUs, msRem, gMs;
static void tick(void)
{
    unsigned long n = hw_cycles(), d = n - tLast, u;
    tLast = n; usRem += d; u = usRem / CYC_PER_US; usRem -= u * CYC_PER_US;
    gUs += u; msRem += u; while (msRem >= 1000UL) { msRem -= 1000UL; gMs++; }
}
static unsigned long us(void) { tick(); return gUs; }

/* ---- the three functions the library asks for */
static unsigned long gDebug, gWide, gSent, gByHand, gSendFail;
void isotp_user_debug(const char *message, ...) { (void)message; gDebug++; }
uint32_t isotp_user_get_ms(void) { tick(); return gMs; }
int isotp_user_send_can(const uint32_t id, const uint8_t *data, const uint8_t size)
{
    unsigned long t0 = us(); unsigned i;
    for (i = 0; i < size; i++) if (data[i] > 0xFFU) gWide++;       /* 16-bit char: bits 8 to 15 are not part of the octet */
    while (!hw_can_tx_free()) if (us() - t0 > 20000UL) { gSendFail++; return ISOTP_RET_ERROR; }
    hw_can_send(id, size, data);                                   /* masks every octet to 8 bits */
    gSent++;
    return ISOTP_RET_OK;
}

/* isotp.c formats one error text with sprintf and never uses it. The real sprintf does not fit next to the buffers in 36 kB of RAM,
   so this test image has an empty one. An application in flash can leave this out. */
int sprintf(char *restrict s, const char *restrict f, ...) { (void)f; s[0] = 0; return 0; }

static IsoTpLink linkA, linkB;
static uint8_t aSend[BIG], bRecv[BIG], aRecv[SMALLBUF], bSend[SMALLBUF];

/* ---- test data: xorshift32, one octet at a time, so a compare needs no second buffer */
static uint32_t gx;
static void gseed(unsigned long s) { gx = (uint32_t)s * 2654435761UL + 1UL; }
static unsigned gnext(void) { gx ^= gx << 13; gx ^= gx >> 17; gx ^= gx << 5; return (unsigned)(gx >> 11) & 0xFFU; }
static void gen(uint8_t *o, unsigned n, unsigned long s) { unsigned i; gseed(s); for (i = 0; i < n; i++) o[i] = (uint8_t)gnext(); }
static int same(const uint8_t *d, unsigned n, unsigned long s) { unsigned i; gseed(s); for (i = 0; i < n; i++) if (d[i] != gnext()) return 0; return 1; }

/* ---- what went over the controller */
#define LOGN 12U
static struct { unsigned long id; unsigned len; unsigned char d[8]; } lg[LOGN];
static unsigned lgn;
static unsigned long rxFrames, cfCount, fcCount, snBad, fcAtLast, blockBad, lastCf, gapMin, gapMax, gapSum, gapN;
static unsigned snNext;
static int silentB; static unsigned long dropCfAfter = 0xFFFFFFFFUL;

static void clearStats(void) { lgn = 0; cfCount = fcCount = snBad = fcAtLast = blockBad = lastCf = 0; gapMin = 0xFFFFFFFFUL; gapMax = gapSum = gapN = 0; snNext = 1; }
static void handle(unsigned long id, unsigned len, unsigned char *d)
{
    unsigned type = d[0] >> 4; unsigned long t = us(); unsigned i;
    rxFrames++;
    if (lgn < LOGN) { lg[lgn].id = id; lg[lgn].len = len; for (i = 0; i < 8U; i++) lg[lgn].d[i] = i < len ? d[i] : 0U; lgn++; }
    if (id == ID_A) {
        if (type == 2U) {
            if ((d[0] & 15U) != snNext) snBad++;
            snNext = (snNext + 1U) & 15U;
            if (cfCount && (g_isotp_bs == 0U || cfCount % g_isotp_bs != 0UL)) { unsigned long g = t - lastCf; gapN++; gapSum += g; if (g < gapMin) gapMin = g; if (g > gapMax) gapMax = g; }
            lastCf = t; cfCount++;
            if (cfCount > dropCfAfter) return;
        }
        if (!silentB) isotp_on_can_message(&linkB, d, (uint8_t)len);
    } else if (id == ID_B) {
        if (type == 3U) { if (fcCount && cfCount - fcAtLast != g_isotp_bs) blockBad++; fcAtLast = cfCount; fcCount++; }
        isotp_on_can_message(&linkA, d, (uint8_t)len);
    }
}
static void step(void)
{
    unsigned long id; unsigned len; unsigned char d[8];
    while (hw_can_recv(&id, &len, d)) handle(id, len, d);
    isotp_poll(&linkA); isotp_poll(&linkB);
}
static void run_ms(unsigned long ms) { unsigned long t0 = us(); while (us() - t0 < ms * 1000UL) step(); }
static void idle(void)
{
    run_ms(5);
    linkA.send_status = linkB.send_status = ISOTP_SEND_STATUS_IDLE; linkA.receive_status = linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE;
    linkA.send_protocol_result = linkB.receive_protocol_result = 0;
}

/* ---- one transfer A to B; returns 1 when B's data equals what was sent */
static unsigned long xus; static uint16_t xgot;
static int xfer(unsigned len, unsigned long seed)
{
    unsigned long t0;
    linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE; clearStats(); xgot = 0;
    gen(bRecv, len, seed);
    t0 = us();
    if (isotp_send(&linkA, bRecv, (uint16_t)len) != ISOTP_RET_OK) return 0;
    memset(bRecv, 0xAA, len);                                      /* so old data cannot pass as received data */
    while (linkB.receive_status != ISOTP_RECEIVE_STATUS_FULL && linkA.send_status != ISOTP_SEND_STATUS_ERROR && us() - t0 < 10000000UL) step();
    xus = us() - t0;
    while (linkA.send_status == ISOTP_SEND_STATUS_INPROGRESS) step();
    if (isotp_receive(&linkB, aSend, BIG, &xgot) != ISOTP_RET_OK) return 0;
    return xgot == len && same(aSend, len, seed);
}
static void pframe(unsigned i) { unsigned k; for (k = 0; k < lg[i].len; k++) { px(lg[i].d[k]); hw_putc(' '); } }
static int feq(unsigned i, unsigned long id, const uint8_t *w)
{
    unsigned k; if (i >= lgn || lg[i].id != id || lg[i].len != 8U) return 0;
    for (k = 0; k < 8U; k++) if (lg[i].d[k] != w[k]) return 0;
    return 1;
}
static void put(unsigned long id, const uint8_t *w) { unsigned long t0 = us(); while (!hw_can_tx_free() && us() - t0 < 20000UL) {} hw_can_send(id, 8, w); gByHand++; run_ms(2); }

/* ---- 1: the bytes on the wire, written out from ISO 15765-2, not taken from the library */
static void wire(void)
{
    uint8_t p[20], w[8]; unsigned i, f, ok;
    gseed(7); for (i = 0; i < 20U; i++) p[i] = (uint8_t)gnext();
    ok = xfer(7, 7); w[0] = 0x07; for (i = 0; i < 7U; i++) w[i + 1U] = p[i];
    check(lgn == 1U && feq(0, ID_A, w), "wire_single_frame_7"); pframe(0); ps("\n");
    check(ok, "single_frame_7_delivered"); kv("got", xgot); ps("\n");
    ok = xfer(1, 7); w[0] = 0x01; w[1] = p[0]; for (i = 2; i < 8U; i++) w[i] = 0;
    check(lgn == 1U && feq(0, ID_A, w), "wire_single_frame_1_padded"); pframe(0); ps("\n");
    ok = xfer(20, 7);
    w[0] = 0x10; w[1] = 0x14; for (i = 0; i < 6U; i++) w[i + 2U] = p[i];
    check(feq(0, ID_A, w), "wire_first_frame_20"); pframe(0); ps("\n");
    w[0] = 0x30; w[1] = 0x08; for (i = 2; i < 8U; i++) w[i] = 0;
    check(feq(1, ID_B, w), "wire_flow_control_bs8_st0"); pframe(1); ps("\n");
    for (f = 0; f < 2U; f++) {
        w[0] = (uint8_t)(0x21U + f); for (i = 0; i < 7U; i++) w[i + 1U] = p[6U + 7U * f + i];
        check(feq(2U + f, ID_A, w), f ? "wire_consecutive_frame_2" : "wire_consecutive_frame_1"); pframe(2U + f); ps("\n");
    }
    check(ok, "transfer_20_delivered"); kv("got", xgot); ps("\n");
    xfer(BIG, 9);
    check(lgn && lg[0].d[0] == 0x1FU && lg[0].d[1] == 0xFFU, "wire_first_frame_4095_length"); pframe(0); ps("\n");
}

/* ---- 2: frames made by hand, as another node would send them, into link B */
static void foreign(void)
{
    uint8_t p[20], w[8]; unsigned i; uint16_t got = 0; int r;
    idle(); clearStats(); gseed(11); for (i = 0; i < 20U; i++) p[i] = (uint8_t)gnext();
    w[0] = 0x05; for (i = 0; i < 7U; i++) w[i + 1U] = i < 5U ? p[i] : 0U;
    put(ID_A, w); r = isotp_receive(&linkB, aSend, BIG, &got);
    check(r == 0 && got == 5U && same(aSend, 5, 11), "handmade_single_frame_received"); kv("got", got); ps("\n");
    idle(); clearStats(); got = 0;
    w[0] = 0x10; w[1] = 20; for (i = 0; i < 6U; i++) w[i + 2U] = p[i];
    put(ID_A, w);
    w[0] = 0x21; for (i = 0; i < 7U; i++) w[i + 1U] = p[6U + i];
    put(ID_A, w);
    w[0] = 0x22; for (i = 0; i < 7U; i++) w[i + 1U] = p[13U + i];
    put(ID_A, w); r = isotp_receive(&linkB, aSend, BIG, &got);
    check(r == 0 && got == 20U && same(aSend, 20, 11), "handmade_multi_frame_received"); kv("got", got); ps("\n");
    idle();
}

/* ---- 3: transfers, block size, separation time */
static void transfers(void)
{
    static const unsigned sz[] = {1, 6, 7, 8, 13, 14, 62, 100, 127, 128, 255, 256, 1000, 4094, 4095};
    unsigned i, k, bad = 0; unsigned long sum = 0, mn = 0xFFFFFFFFUL, mx = 0;
    for (i = 0; i < sizeof(sz) / sizeof(sz[0]); i++) for (k = 0; k < 3U; k++) if (!xfer(sz[i], 100UL + i * 3UL + k) || snBad) bad++;
    check(bad == 0U, "sizes_1_to_4095"); kv("sizes", sizeof(sz) / sizeof(sz[0])); kv("transfers", 3L * (long)(sizeof(sz) / sizeof(sz[0]))); kv("bad", bad); ps("\n");
    for (bad = 0, k = 0; k < 20U; k++) { if (!xfer(100, 500UL + k)) bad++; sum += xus; if (xus < mn) mn = xus; if (xus > mx) mx = xus; }
    check(bad == 0U, "transfer_100_x20"); kv("bad", bad); kv("mean_us", sum / 20UL); kv("min_us", mn); kv("max_us", mx); ps("\n");
    for (bad = 0, sum = mx = 0, mn = 0xFFFFFFFFUL, k = 0; k < 20U; k++) {
        if (!xfer(BIG, 600UL + k) || snBad || blockBad || cfCount != 585UL || fcCount != 74UL) bad++;
        sum += xus; if (xus < mn) mn = xus; if (xus > mx) mx = xus;
    }
    check(bad == 0U, "transfer_4095_x20"); kv("bad", bad); kv("cf", cfCount); kv("fc", fcCount); kv("mean_us", sum / 20UL); kv("min_us", mn); kv("max_us", mx); kv("gap_mean_us", gapN ? gapSum / gapN : 0UL); ps("\n");
    g_isotp_bs = 4; i = xfer(BIG, 701); check(i && !blockBad && !snBad && fcCount == 147UL, "block_size_4"); kv("fc", fcCount); kv("block_violations", blockBad); kv("us", xus); ps("\n");
    g_isotp_bs = 1; i = xfer(1000, 702); check(i && !blockBad && !snBad && fcCount == 142UL, "block_size_1"); kv("fc", fcCount); kv("us", xus); ps("\n");
    g_isotp_bs = 0; i = xfer(BIG, 703); check(i && !snBad && fcCount == 1UL, "block_size_0_no_more_flow_control"); kv("fc", fcCount); kv("us", xus); ps("\n");
    g_isotp_bs = 8; g_isotp_stmin = 2; i = xfer(1000, 704); check(i && gapN && gapMin >= 2000UL, "separation_2_ms"); kv("gaps", gapN); kv("min_us", gapMin); kv("mean_us", gapN ? gapSum / gapN : 0UL); kv("max_us", gapMax); ps("\n");
    g_isotp_stmin = 5; i = xfer(1000, 705); check(i && gapN && gapMin >= 5000UL, "separation_5_ms"); kv("gaps", gapN); kv("min_us", gapMin); kv("mean_us", gapN ? gapSum / gapN : 0UL); kv("max_us", gapMax); ps("\n");
    g_isotp_stmin = 0;
    gen(aRecv, 100, 800); idle(); clearStats(); { uint16_t got = 0; unsigned long t0 = us(); int r = isotp_send(&linkB, aRecv, 100);
      memset(aRecv, 0xAA, 100);
      while (linkA.receive_status != ISOTP_RECEIVE_STATUS_FULL && us() - t0 < 1000000UL) step();
      run_ms(2); r |= isotp_receive(&linkA, aSend, BIG, &got); check(r == 0 && got == 100U && same(aSend, 100, 800), "other_direction_100"); kv("got", got); ps("\n"); }
}

/* ---- 4: things that go wrong */
static void errors(void)
{
    uint8_t w[8]; unsigned i; uint16_t got = 0; unsigned long t0; int r;
    idle(); clearStats(); silentB = 1; gen(bRecv, 200, 900); t0 = us(); isotp_send(&linkA, bRecv, 200);
    while (linkA.send_status == ISOTP_SEND_STATUS_INPROGRESS && us() - t0 < 2000000UL) step();
    t0 = us() - t0; silentB = 0;
    check(linkA.send_protocol_result == ISOTP_PROTOCOL_RESULT_TIMEOUT_BS && t0 >= 100000UL && t0 <= 103000UL, "no_flow_control_times_out"); kv("result", linkA.send_protocol_result); kv("us", t0); ps("\n");
    idle(); check(xfer(200, 901), "clean_transfer_after_it"); ps("\n");
    idle(); clearStats(); dropCfAfter = 3; gen(bRecv, 200, 902); isotp_send(&linkA, bRecv, 200); t0 = 0;
    { unsigned long s = us(); while (us() - s < 1000000UL) { step(); if (cfCount >= 3UL && !t0) t0 = us(); if (cfCount >= 3UL && linkB.receive_status != ISOTP_RECEIVE_STATUS_INPROGRESS) break; } }
    t0 = us() - t0; dropCfAfter = 0xFFFFFFFFUL;
    check(linkB.receive_protocol_result == ISOTP_PROTOCOL_RESULT_TIMEOUT_CR && t0 >= 100000UL && t0 <= 103000UL, "sender_goes_quiet_times_out"); kv("result", linkB.receive_protocol_result); kv("us", t0); ps("\n");
    run_ms(150); idle(); check(xfer(200, 903), "clean_transfer_after_it"); ps("\n");
    idle(); w[0] = 0x10; w[1] = 20; for (i = 2; i < 8U; i++) w[i] = (uint8_t)i;
    put(ID_A, w); w[0] = 0x22; put(ID_A, w); r = isotp_receive(&linkB, aSend, BIG, &got);
    check(linkB.receive_protocol_result == ISOTP_PROTOCOL_RESULT_WRONG_SN && r == ISOTP_RET_NO_DATA, "skipped_sequence_number_refused"); kv("result", linkB.receive_protocol_result); ps("\n");
    idle(); w[0] = 0x10; put(ID_A, w); w[0] = 0x21; put(ID_A, w); put(ID_A, w); r = isotp_receive(&linkB, aSend, BIG, &got);
    check(linkB.receive_protocol_result == ISOTP_PROTOCOL_RESULT_WRONG_SN && r == ISOTP_RET_NO_DATA, "repeated_sequence_number_refused"); kv("result", linkB.receive_protocol_result); ps("\n");
    idle(); clearStats(); linkB.receive_buf_size = 500; gen(bRecv, 1000, 904); isotp_send(&linkA, bRecv, 1000); t0 = us();
    while (linkA.send_status == ISOTP_SEND_STATUS_INPROGRESS && us() - t0 < 500000UL) step();
    for (i = 1; i < 8U; i++) w[i] = 0; w[0] = 0x32;
    check(linkA.send_protocol_result == ISOTP_PROTOCOL_RESULT_BUFFER_OVFLW && linkB.receive_protocol_result == ISOTP_PROTOCOL_RESULT_BUFFER_OVFLW && feq(1, ID_B, w), "message_too_big_refused"); kv("sender_result", linkA.send_protocol_result); pframe(1); ps("\n");
    linkB.receive_buf_size = BIG; idle(); check(xfer(1000, 905), "clean_transfer_after_it"); ps("\n");
    r = isotp_send(&linkB, bRecv, SMALLBUF + 1U); check(r == ISOTP_RET_OVERFLOW, "send_larger_than_send_buffer_refused"); kv("ret", r); ps("\n");
}

int main(void)
{
    hw_init(); tLast = hw_cycles();
    { unsigned long t0 = us(); while (us() - t0 < 1500000UL) {} }      /* the loader detaches in this time */
    ps("\nBEGIN isotp-c on LAUNCHXL-F2800137, DCAN internal loopback, 1 Mbit/s\n");
    hw_can_init(1000000UL);
    isotp_init_link(&linkA, ID_A, aSend, BIG, aRecv, SMALLBUF);
    isotp_init_link(&linkB, ID_B, bSend, SMALLBUF, bRecv, BIG);
#ifdef ISOTP_BYTE_ORDER_LITTLE_ENDIAN
    ps("INFO layout=little_endian ");
#else
    ps("INFO layout=big_endian_default ");
#endif
    kv("char_bits", 8L * (long)(sizeof(long) == 2U ? 2 : 1)); kv("frame_words", sizeof(IsoTpCanMessage)); kv("link_words", sizeof(IsoTpLink)); ps("\n");
    wire(); foreign(); transfers(); errors();
    check(gSendFail == 0UL && gSent + gByHand == rxFrames, "no_frame_lost"); kv("sent", gSent); kv("by_hand", gByHand); kv("received", rxFrames); kv("send_fail", gSendFail); ps("\n");
    ps("INFO "); kv("words_above_255_given_to_the_send_callback", gWide); ps("\n");
    ps("ISOTP CHECK: "); ps(gFail ? "FAIL" : "PASS"); ps(" ("); pu(gPass); ps(" checks passed, "); pu(gFail); ps(" failed)\n");
    for (;;) { unsigned long t0 = us(); while (us() - t0 < 1000000UL) {} hw_led((int)(gMs / 1000UL) & 1); ps("IDLE\n"); }
}
