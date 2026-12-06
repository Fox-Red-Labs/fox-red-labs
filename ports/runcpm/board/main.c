/* RunCPM (upstream main.c, unchanged) on the LP-AM243 R5F core 0, bare metal. Console on UART0 at 115200 8N1; the CP/M drives are in
 * a RAM disk (ramdisk.h) filled at start from the files build.sh embeds. This file is the board layer: start-up, the UART, a 64-bit
 * cycle clock and the few I/O ports a CP/M program may read (UPTIME.COM prints the clock). Build: ports/runcpm/build.sh */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/HwiP.h>
#include <kernel/dpl/CycleCounterP.h>

#define CPU_HZ 800000000ull /* the R5F at 800 MHz (am243x/README.md measures 799.98) */

typedef struct { const char *name; const unsigned char *data; unsigned size; } disk_file;
extern const disk_file disk_files[];
extern const unsigned disk_file_count;
extern int runcpm_main(int argc, char *argv[]); /* upstream main(), renamed by -Dmain=runcpm_main */
extern void am243_disk_init(void);                  /* the RAM disk lives with upstream main.c (abstraction_am243.h) */
extern int am243_disk_add(const char *name, const unsigned char *data, unsigned size);
extern unsigned am243_disk_free_chunks(void);

#define UART0 0x02800000u
#define U_RHR (*(volatile uint32_t *)(UART0 + 0x00))
#define U_LSR (*(volatile uint32_t *)(UART0 + 0x14))

extern uint32_t am243_millis(void);
/* The exerciser's own start and end lines mark its run time on the board's clock: the first byte of "Z80 instruction exerciser" and the
 * last of "Tests complete" are matched in the console stream, and the difference is reported at the next prompt as RUNCPM EXERCISER_MS. */
static uint32_t ex_start, ex_end; static int ex_a, ex_b, ex_have_start, ex_have_end, ex_report;
static void ex_watch(uint8_t c) {
    static const char sa[] = "Z80 instruction exerciser", sb[] = "Tests complete";
    ex_a = (c == (uint8_t)sa[ex_a]) ? ex_a + 1 : (c == (uint8_t)sa[0] ? 1 : 0);
    ex_b = (c == (uint8_t)sb[ex_b]) ? ex_b + 1 : (c == (uint8_t)sb[0] ? 1 : 0);
    if (ex_a == (int)sizeof sa - 1) { ex_a = 0; ex_start = am243_millis(); ex_have_start = 1; ex_have_end = 0; }
    if (ex_b == (int)sizeof sb - 1) { ex_b = 0; if (ex_have_start) { ex_end = am243_millis(); ex_have_end = 1; ex_report = 1; } }
}
void am243_putch(uint8_t c) { while (!(U_LSR & 0x20u)) { } U_RHR = (uint32_t)c; ex_watch(c); }
int am243_kbhit(void) { return (U_LSR & 1u) != 0; }
extern uint32_t am243_millis(void);
/* The first time CP/M waits for a key the prompt is on the screen: report the board's clock then (boot time, from the cycle counter). */
uint8_t am243_getch(void) {
    static int first = 1;
    if (ex_report) {
        ex_report = 0;
        char b[48]; snprintf(b, sizeof b, "\r\nRUNCPM EXERCISER_MS=%u\r\n", (unsigned)(ex_end - ex_start));
        for (char *q = b; *q; q++) { while (!(U_LSR & 0x20u)) { } U_RHR = (uint8_t)*q; }
    }
    if (first) {
        first = 0;
        char b[48]; uint32_t ms = am243_millis();
        snprintf(b, sizeof b, "\r\nRUNCPM PROMPT_MS=%u\r\n", (unsigned)ms);
        for (char *q = b; *q; q++) am243_putch((uint8_t)*q);
    }
    while (!(U_LSR & 1u)) { }
    return (uint8_t)(U_RHR & 0xffu);
}

/* A 64-bit cycle count from the 32-bit PMU counter: every reader and a 500 ms clock callback add the difference since the last look. */
static uint64_t cyc_acc;
static uint32_t cyc_last;
static ClockP_Object cyc_clock;

static uint64_t cycles64(void) {
    uintptr_t key = HwiP_disable();
    uint32_t now = CycleCounterP_getCount32();
    cyc_acc += (uint32_t)(now - cyc_last);
    cyc_last = now;
    uint64_t v = cyc_acc;
    HwiP_restore(key);
    return v;
}

static void cyc_tick(ClockP_Object *obj, void *args) { (void)obj; (void)args; (void)cycles64(); }

uint32_t am243_millis(void) { return (uint32_t)(cycles64() / (CPU_HZ / 1000)); }

static uint32_t latched_ms;
uint32_t am243_port_in(uint32_t port) {
    switch (port & 0xffu) {
    case 0xF0: latched_ms = am243_millis(); return latched_ms >> 24;
    case 0xF1: return (latched_ms >> 16) & 0xffu;
    case 0xF2: return (latched_ms >> 8) & 0xffu;
    case 0xF3: return latched_ms & 0xffu;
    default: return 0;
    }
}
void am243_port_out(uint32_t port, uint32_t value) { (void)port; (void)value; }

/* upstream names usleep() in its CPU-throttle branch (CPU_SPEED, off here); the board has no libc one */
int usleep(unsigned us) { uint64_t end = cycles64() + (uint64_t)us * (CPU_HZ / 1000000u); while (cycles64() < end) { } return 0; }

static void say(const char *s) { while (*s) { if (*s == '\n') am243_putch('\r'); am243_putch((uint8_t)*s++); } }

int main(void)
{
    System_init();
    Board_init();
    Drivers_open();
    Board_driversOpen();
    CycleCounterP_reset();
    cyc_acc = 0; cyc_last = CycleCounterP_getCount32();
    ClockP_Params cp;
    ClockP_Params_init(&cp);
    cp.timeout = ClockP_usecToTicks(500000u);
    cp.period = ClockP_usecToTicks(500000u);
    cp.callback = cyc_tick;
    cp.start = 1;
    ClockP_construct(&cyc_clock, &cp);

    am243_disk_init();
    for (unsigned i = 0; i < disk_file_count; i++)
        if (am243_disk_add(disk_files[i].name, disk_files[i].data, disk_files[i].size)) say("RUNCPM: disk fill failed\n");
    char b[96];
    snprintf(b, sizeof b, "\nRUNCPM READY disk=%u files, %u of %u chunks free\n", disk_file_count, am243_disk_free_chunks(), 160u);
    say(b);
    runcpm_main(0, 0);
    say("\nRUNCPM EXITED\n");
    for (;;) { }
}
