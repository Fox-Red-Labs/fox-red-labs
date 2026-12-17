/* Sensor-fusion benchmark: the timed run on a board. SPDX-License-Identifier: BSD-3-Clause
 *
 * One check pass per mode (checksum of every quaternion, compared on the Mac with the reference), then FB_PASSES timed
 * passes of each mode and of the empty loop at 256, 512 and 1,024 rows; the best pass of each is kept.
 *   start-up cost per update = (T(256) - E(256)) / 256          the library's first 3 s (300 updates at 100 Hz) differ:
 *                                                                the gain ramps, and the 6-axis call zeroes the heading
 *                                                                with atan2f, sinf and cosf on every update
 *   steady cost per update   = ((T(1024) - T(512)) - (E(1024) - E(512))) / 512
 * T is a mode's pass, E the empty loop's. Everything is printed on the console and left in fb_report for a debugger. */
#include "fb_core.h"
#include "fb_port.h"

#ifndef FB_PASSES
#define FB_PASSES 5
#endif
#define FB_MAGIC 0x46423031ul /* "FB01" */

typedef struct {
    uint32_t magic, done, rows, state_bytes, clock_hz;
    uint32_t sum9, sum6, q9[4], q6[4];
    uint32_t best9[3], best6[3], beste[3]; /* best cycles per whole pass at 256, 512 and 1,024 rows */
    uint32_t last9[3], last6[3], laste[3]; /* the last pass, to show the spread */
    uint32_t timer_pair;                   /* two counter reads back to back */
    uint32_t startup9_x10, startup6_x10, steady9_x10, steady6_x10; /* cycles per update, times ten */
} fb_report_t;

volatile fb_report_t fb_report;

static void put_str(const char *s) {
    while (*s) {
        fb_port_putchar(*s++);
    }
}

static void put_hex(uint32_t v) {
    int i;
    for (i = 28; i >= 0; i -= 4) {
        fb_port_putchar("0123456789abcdef"[(v >> i) & 15u]);
    }
}

static void put_dec(uint32_t v) {
    char b[10];
    int n = 0;
    do {
        b[n++] = (char) ('0' + (int) (v % 10u));
        v /= 10u;
    } while (v);
    while (n) {
        fb_port_putchar(b[--n]);
    }
}

static void put_kv(const char *k, uint32_t v) {
    put_str(k);
    put_dec(v);
}

static uint32_t timed(uint32_t mode, uint32_t rows) {
    fb_result_t r;
    const uint32_t t0 = fb_port_cycles();
    fb_run(mode, rows, &r, 0);
    return fb_port_cycles() - t0;
}

static void put_q(const char *k, const uint32_t *q) {
    int i;
    put_str(k);
    for (i = 0; i < 4; i++) {
        if (i) {
            fb_port_putchar(',');
        }
        put_hex(q[i]);
    }
}

int fb_main(void) {
    const uint32_t rows = fb_table_rows();
    fb_result_t r;
    uint32_t t0, i, k, d;

    fb_report.magic = FB_MAGIC;
    fb_report.done = 0;
    fb_report.rows = rows;
    fb_report.state_bytes = fb_state_bytes();
    fb_report.clock_hz = fb_port_clock_hz();
    put_kv("\r\nfb v1 rows=", rows);
    put_kv(" state=", fb_report.state_bytes);
    put_kv(" clock_hz=", fb_report.clock_hz);
    put_str("\r\n");

    fb_run(FB_MODE_9AXIS | FB_SUM, rows, &r, 0);
    fb_report.sum9 = r.checksum;
    put_str("fb sum9=");
    put_hex(r.checksum);
    for (i = 0; i < 4u; i++) {
        fb_report.q9[i] = r.q[i];
    }
    put_q(" q9=", r.q);
    put_str("\r\n");
    fb_run(FB_MODE_6AXIS | FB_SUM, rows, &r, 0);
    fb_report.sum6 = r.checksum;
    put_str("fb sum6=");
    put_hex(r.checksum);
    for (i = 0; i < 4u; i++) {
        fb_report.q6[i] = r.q[i];
    }
    put_q(" q6=", r.q);
    put_str("\r\n");

    t0 = fb_port_cycles();
    fb_report.timer_pair = fb_port_cycles() - t0;
    for (k = 0; k < 3u; k++) {
        fb_report.best9[k] = fb_report.best6[k] = fb_report.beste[k] = 0xFFFFFFFFul;
    }
    for (i = 0; i < FB_PASSES; i++) {
        for (k = 0; k < 3u; k++) {
            const uint32_t n = 256ul << k;
            d = timed(FB_MODE_9AXIS, n);
            fb_report.last9[k] = d;
            if (d < fb_report.best9[k]) {
                fb_report.best9[k] = d;
            }
            put_kv("fb pass=", i + 1u);
            put_kv(" rows=", n);
            put_kv(" c9=", d);
            d = timed(FB_MODE_6AXIS, n);
            fb_report.last6[k] = d;
            if (d < fb_report.best6[k]) {
                fb_report.best6[k] = d;
            }
            put_kv(" c6=", d);
            d = timed(FB_MODE_EMPTY, n);
            fb_report.laste[k] = d;
            if (d < fb_report.beste[k]) {
                fb_report.beste[k] = d;
            }
            put_kv(" ce=", d);
            put_str("\r\n");
        }
    }
    for (k = 0; k < 3u; k++) {
        put_kv("fb best rows=", 256ul << k);
        put_kv(" c9=", fb_report.best9[k]);
        put_kv(" c6=", fb_report.best6[k]);
        put_kv(" ce=", fb_report.beste[k]);
        put_str("\r\n");
    }
    d = fb_report.beste[2] - fb_report.beste[1];
    fb_report.startup9_x10 = ((fb_report.best9[0] - fb_report.beste[0]) * 10u + 128u) / 256u;
    fb_report.startup6_x10 = ((fb_report.best6[0] - fb_report.beste[0]) * 10u + 128u) / 256u;
    fb_report.steady9_x10 = ((fb_report.best9[2] - fb_report.best9[1] - d) * 10u + 256u) / 512u;
    fb_report.steady6_x10 = ((fb_report.best6[2] - fb_report.best6[1] - d) * 10u + 256u) / 512u;
    put_kv("fb timer_pair=", fb_report.timer_pair);
    put_kv(" startup_cycles_per_update_x10 9axis=", fb_report.startup9_x10);
    put_kv(" 6axis=", fb_report.startup6_x10);
    put_kv(" steady_cycles_per_update_x10 9axis=", fb_report.steady9_x10);
    put_kv(" 6axis=", fb_report.steady6_x10);
    put_str("\r\nfb done\r\n");
    fb_report.done = 1;
    return 0;
}
