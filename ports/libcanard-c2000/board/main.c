/* libcanard self-check image for the LAUNCHXL-F2800137 (C28x, 16-bit char). Runs board/test_core.c at power-up and prints one line per
 * check on SCI-A (the probe's serial port, 115200 8N1), then an IDLE line once a second.
 * The frame link of the checks is the DCAN classic CAN controller in internal loopback: link_tx() writes one frame into the transmit
 * mailbox, the controller sends it at 1 Mbit/s and a receive mailbox takes it back, link_rx() reads it. */
#include <limits.h>
#include <stdint.h>
#include "canard.h"
#include "hw.h"
#include "test_core.h"

#define BITRATE 1000000UL
static unsigned long gSent, gRcvd, gLost;

void plat_putc(int c) { if (c == '\n') hw_putc('\r'); hw_putc(c); }
void app_assert_fail(int line);
extern void test_puts(const char *s);
static void puts_(const char *s) { while (*s) plat_putc(*s++); }
static void putx(unsigned long v) { unsigned d = 4; puts_("0x"); while (d) { d--; plat_putc("0123456789ABCDEF"[(v >> (4U * d)) & 15UL]); } }
static void putu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10u)); v /= 10u; } while (v); while (n) plat_putc(b[--n]); }

int link_tx(uint32_t id, const unsigned char *d, unsigned len)
{
    if (gSent != gRcvd) return 0;
    {
        unsigned long t = hw_cycles();
        while (!hw_can_tx_free()) { if (hw_cycles() - t > 12000000UL) return 0; }
    }
    hw_can_send(id, len, d);
    gSent++;
    return 1;
}
int link_rx(uint32_t *id, unsigned char *d, unsigned *len)
{
    unsigned long i; unsigned n;
    if (!hw_can_recv(&i, &n, d)) return 0;
    *id = (uint32_t)i; *len = n; gRcvd++;
    return 1;
}
void link_wait(void)
{
    unsigned long t = hw_cycles();
    while (gSent != gRcvd) {
        if (hw_can_pending()) return;                           /* the frame is back: link_rx() takes it */
        if (hw_cycles() - t > 1200000UL) { gLost += gSent - gRcvd; gRcvd = gSent; return; } /* 10 ms: it is lost */
    }
}
unsigned long link_sent(void) { return gSent; }
unsigned long link_rcvd(void) { return gRcvd; }
unsigned long link_lost(void) { return gLost; }

static void info(void)
{
    puts_("INFO board CHAR_BIT="); putu(CHAR_BIT);
    puts_(" sizeof(int)="); putu(sizeof(int));
    puts_(" sizeof(void*)="); putu(sizeof(void *));
    puts_(" sizeof(uint_least8_t)="); putu(sizeof(uint_least8_t));
    puts_(" sizeof(size_t)="); putu(sizeof(size_t));
    puts_(" sizeof(canard_us_t)="); putu(sizeof(canard_us_t));
    puts_(" sizeof(canard_t)="); putu(sizeof(canard_t));
    puts_(" sizeof(canard_subscription_t)="); putu(sizeof(canard_subscription_t));
    puts_("\n");
}

int main(void)
{
    unsigned long n = 0, t;
    hw_init();
    puts_("\nlibcanard on LAUNCHXL-F2800137, DCAN internal loopback\n");
    if (hw_can_init(BITRATE) != 0) { puts_("FAIL hw_can_init\n"); for (;;) {} }
    plat_cycles = hw_cycles;
    plat_info = info;
    (void)test_main();
    puts_("BOARD can_block frames_sent="); putu(gSent); puts_(" frames_read_back="); putu(gRcvd); puts_(" lost="); putu(gLost);
    puts_(" bit_rate="); putu(BITRATE); puts_(" error_status_reg="); putx(hw_can_status()); puts_("\n");
    {   /* 200 frames of 8 octets straight through the controller, no library: software plus wire time per frame */
        unsigned char d[8] = {1, 2, 3, 4, 5, 6, 7, 8}, r[8]; unsigned long t0, t1, i; unsigned n, ok = 0; uint32_t id;
        t0 = hw_cycles();
        for (i = 0; i < 200UL; i++) {
            if (!link_tx(0x1063E90BUL, d, 8)) break;
            link_wait();
            if (link_rx(&id, r, &n) && n == 8U && id == 0x1063E90BUL && r[7] == 8U) ok++;
        }
        t1 = hw_cycles() - t0;
        puts_("TIME link_only frames="); putu(200); puts_(" ok="); putu(ok); puts_(" total_cycles="); putu(t1); puts_(" per_frame_cycles="); putu(t1 / 200UL); puts_("\n");
    }
    t = hw_cycles();
    for (;;) {
        if (hw_cycles() - t >= 120000000UL) { t += 120000000UL; n++; hw_led((int)(n & 1)); puts_("IDLE "); putu(n); plat_putc('\n'); }
    }
}

void app_assert_fail(int line)
{
    puts_("ASSERT canard.c line "); putu((unsigned long)line); puts_("\n");
    for (;;) {}
}
