/* SPDX-License-Identifier: BSD-3-Clause */
/* Host test of scope.c: runs the library on the Mac with a fake UART and writes what it sent plus what it should have sent.
 *   cc -std=c99 -Wall -Wextra -fno-strict-aliasing -I../scope test_scope.c ../scope/scope.c -o test_scope && ./test_scope <out dir>
 * Every byte handed to the UART is a uint16_t that must be 0..255, as on the C28x where a char is 16 bits. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scope.h"

static FILE *wire;                 /* bytes the library sent */
static unsigned bad_byte = 0;      /* words above 0xFF seen on the UART */
static unsigned accept_chunk = 5;  /* the fake UART takes at most this many bytes per call */
static unsigned cs_depth = 0;

uint16_t scope_uart_write(const uint16_t *bytes, uint16_t n)
{
    uint16_t k = (n < accept_chunk) ? n : (uint16_t)accept_chunk, i;
    for (i = 0; i < k; i++) { if (bytes[i] > 0xFFu) bad_byte++; fputc((int)(bytes[i] & 0xFFu), wire); }
    return k;
}
uint16_t scope_cs_enter(void) { cs_depth++; return 0; }
void scope_cs_exit(uint16_t saved) { (void)saved; cs_depth--; }

static volatile uint16_t v_u16; static volatile int16_t v_s16; static volatile uint32_t v_u32; static volatile int32_t v_s32; static volatile float v_f32;
static scope_t sc; static uint16_t ring[600]; static uint16_t tx[64];

static void channels(void)
{
    scope_init(&sc, ring, 600, tx, 64);
    scope_add(&sc, &v_u16, SCOPE_T_U16); scope_add(&sc, &v_s16, SCOPE_T_S16); scope_add(&sc, &v_u32, SCOPE_T_U32);
    scope_add(&sc, &v_s32, SCOPE_T_S32); scope_add(&sc, &v_f32, SCOPE_T_F32);
}

static void step(unsigned k)         /* signals as a function of the interrupt number */
{
    v_u16 = (uint16_t)(k * 7u); v_s16 = (int16_t)(((int)(k % 200u) - 100) * 300);
    v_u32 = 0xFFFF0000UL + (uint32_t)k * 70001UL; v_s32 = -2000000000L + (int32_t)k * 123457L;
    v_f32 = (float)((int)(k % 50u) - 25) * 0.37f;
}

static void expect_row(FILE *e, const char *tag, unsigned idx)
{
    fprintf(e, "%s %u %u %d %lu %ld %.9g\n", tag, idx, (unsigned)v_u16, (int)v_s16, (unsigned long)v_u32, (long)v_s32, (double)v_f32);
}

int main(int argc, char **argv)
{
    char path[512]; FILE *e; unsigned k, stored = 0, i;
    uint16_t out[64], n, payload[2];
    if (argc < 2) { fprintf(stderr, "usage: test_scope <out dir>\n"); return 2; }

    /* 1. one fixed frame and the CRC check value */
    snprintf(path, sizeof path, "%s/vectors.txt", argv[1]); e = fopen(path, "w");
    { const uint16_t chk[9] = { '1','2','3','4','5','6','7','8','9' }; fprintf(e, "crc %04X\n", scope_crc16(chk, 9)); }
    payload[0] = 0x1234; payload[1] = 0xFFEE;
    n = scope_pack_frame(out, 0xFFFE, 2, 1, 2, 0, 0x01020304UL, 0xABCD, payload, 2);
    fprintf(e, "frame"); for (i = 0; i < n; i++) { if (out[i] > 0xFF) bad_byte++; fprintf(e, " %02X", out[i]); } fprintf(e, "\n");
    fclose(e);

    /* 2. free run, decimation 3, a UART that takes 40 bytes a call, drain called every 4th interrupt: the ring never fills */
    snprintf(path, sizeof path, "%s/free.bin", argv[1]); wire = fopen(path, "wb");
    snprintf(path, sizeof path, "%s/free.exp", argv[1]); e = fopen(path, "w");
    accept_chunk = 40; channels(); scope_start(&sc, 3);
    for (k = 0; k < 6000; k++) {
        uint16_t w0;
        step(k); w0 = sc.w; scope_sample(&sc);
        if (sc.w != w0) { expect_row(e, "S", stored); stored++; }
        if (k == 1000) { static const uint16_t uw[3] = { 0xBEEF, 1, 0xFFFF }; if (!scope_send_user(&sc, uw, 3)) bad_byte++; }
        if ((k & 3u) == 0u) scope_drain(&sc);
    }
    scope_stop(&sc); for (k = 0; k < 2000 && scope_drain(&sc); k++) { }
    fprintf(e, "END stored %u drops %u frames %lu\n", stored, (unsigned)sc.drops, (unsigned long)sc.frames_sent);
    fclose(e); fclose(wire);

    /* 3. free run with a slow drain: the ring fills, samples are dropped and counted */
    snprintf(path, sizeof path, "%s/drops.bin", argv[1]); wire = fopen(path, "wb");
    snprintf(path, sizeof path, "%s/drops.exp", argv[1]); e = fopen(path, "w");
    accept_chunk = 3; channels(); scope_start(&sc, 1); stored = 0;
    for (k = 0; k < 3000; k++) {
        uint16_t w0; step(k); w0 = sc.w; scope_sample(&sc);
        if (sc.w != w0) { expect_row(e, "S", stored); stored++; }
        if ((k % 40u) == 0u) scope_drain(&sc);
    }
    scope_stop(&sc); for (k = 0; k < 100000 && scope_drain(&sc); k++) { }
    fprintf(e, "END stored %u drops %u frames %lu\n", stored, (unsigned)sc.drops, (unsigned long)sc.frames_sent);
    fclose(e); fclose(wire);

    /* 4. triggered capture: channel 1 (s16) rising through 0, 10 before, 25 after, re-armed, three captures */
    snprintf(path, sizeof path, "%s/trig.bin", argv[1]); wire = fopen(path, "wb");
    snprintf(path, sizeof path, "%s/trig.exp", argv[1]); e = fopen(path, "w");
    accept_chunk = 5; channels();
    if (scope_arm_i32(&sc, 2, 1, 0, SCOPE_EDGE_RISING, 10, 25, 1) != 0) { fprintf(stderr, "arm failed\n"); return 1; }
    {   /* keep our own copy of every stored sample so the expected window can be written */
        static unsigned long row_u32[4000]; static long row_s32[4000]; static unsigned row_u16[4000]; static int row_s16[4000]; static float row_f[4000];
        unsigned count = 0, caps = 0, k0;
        for (k = 0; k < 4000 && caps < 3; k++) {
            uint16_t w0, st0; step(k); w0 = sc.w; st0 = sc.state; scope_sample(&sc);
            if (sc.w != w0) { row_u16[count] = v_u16; row_s16[count] = v_s16; row_u32[count] = v_u32; row_s32[count] = v_s32; row_f[count] = v_f32; count++; }
            if (st0 != SCOPE_DONE && sc.state == SCOPE_DONE) {
                unsigned first = count - (10u + 1u + 25u);
                fprintf(e, "CAP %u trig_idx 10\n", caps);
                for (k0 = 0; k0 < 36u; k0++) fprintf(e, "R %u %u %d %lu %ld %.9g\n", k0, row_u16[first + k0], row_s16[first + k0], row_u32[first + k0], row_s32[first + k0], (double)row_f[first + k0]);
                caps++;
                for (i = 0; i < 4000 && sc.state == SCOPE_DONE; i++) scope_drain(&sc);   /* send it; the library re-arms */
                count = 0;                       /* the library restarts its ring when it re-arms */
            }
        }
        for (i = 0; i < 2000; i++) scope_drain(&sc);
    }
    fclose(e); fclose(wire);

    /* 5. pre-trigger: channel 1 crosses 0 upward every 8 samples, 20 before, 5 after, re-armed: every capture must hold all 20 */
    snprintf(path, sizeof path, "%s/pre.bin", argv[1]); wire = fopen(path, "wb");
    accept_chunk = 5; channels();
    if (scope_arm_i32(&sc, 1, 1, 0, SCOPE_EDGE_RISING, 20, 5, 1) != 0) { fprintf(stderr, "arm failed\n"); return 1; }
    {
        unsigned caps = 0;
        for (k = 0; k < 4000 && caps < 6; k++) {
            uint16_t st0; step(k); v_s16 = (int16_t)(((k % 8u) < 4u) ? -100 : 100);
            st0 = sc.state; scope_sample(&sc);
            if (st0 != SCOPE_DONE && sc.state == SCOPE_DONE) {
                caps++;
                for (i = 0; i < 4000 && sc.state == SCOPE_DONE; i++) scope_drain(&sc);
            }
        }
        for (i = 0; i < 2000; i++) scope_drain(&sc);
    }
    fclose(wire);
    printf("bad_byte %u critical-section depth %u\n", bad_byte, cs_depth);
    return (bad_byte == 0 && cs_depth == 0) ? 0 : 1;
}
