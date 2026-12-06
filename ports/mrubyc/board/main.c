/* mruby/c on the LP-MSPM0L2228: start-up, a built-in Ruby program linked into flash, and a small host protocol that loads more
   bytecode into RAM and runs it, so a new program needs no reflash. Lines that start with byte 0x01 are the protocol; programs
   print to the same UART and their text is left alone.
     host -> board   \x01T <n>\n  then n bytes   store a program (RITE bytecode from mrbc) in the RAM buffer; board answers \x01K <index> <free>\n
     host -> board   \x01G\n                     run every stored program as one task each under the scheduler, until all end
     host -> board   \x01B <k>\n                 run built-in program k (flash)
     host -> board   \x01H\n                     pool and stack numbers
     host -> board   \x01R\n                     restart the chip
     board -> host   \x01S <ms>\n                start-up banner printed <ms> after SysTick started
     board -> host   \x01Y\n                     ready for protocol lines (after the boot program ended)
     board -> host   \x01D <rc> <ms> <pool total> <used now> <free now> <fragments> <words touched> <peak used> <stack never used>\n
     board -> host   \x01A <message>\n           fatal error (out of memory...); the chip restarts, the banner follows */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mrubyc.h"
#include "board.h"
#include "ti_msp_dl_config.h"
#include "progs.h"

#ifndef POOL_BYTES
#define POOL_BYTES 16384
#endif
#ifndef PROG_BYTES
#define PROG_BYTES 4096
#endif
#define PAINT 0xA5A5A5A5u
#define MRUBYC_VER "4.0.0"
#define MRUBY_VER "4.0"
#define MAX_PROGS 4

static uint8_t gPool[POOL_BYTES] __attribute__((aligned(8)));
static uint8_t gProg[PROG_BYTES] __attribute__((aligned(8)));
static unsigned gProgUsed, gProgCount, gProgOff[MAX_PROGS];

extern void board_classes_init(void);

static void out(const char *s) { while (*s) board_putc((uint8_t) *s++); }
static void outf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void outf(const char *fmt, ...)
{
    char b[160]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap); out(b);
}

static unsigned pool_touched_words(void)
{
    unsigned n = 0;
    const uint32_t *p = (const uint32_t *) gPool;
    for (unsigned i = 0; i < POOL_BYTES / 4; i++) if (p[i] != PAINT) n++;
    return n;
}

static void report_done(int rc, uint32_t ms)
{
    struct MRBC_ALLOC_STATISTICS st; unsigned peak = 0;
    mrbc_alloc_statistics(&st);
#ifdef MRBC_USE_ALLOC_PROF
    { struct MRBC_ALLOC_PROF pr; mrbc_alloc_get_profiling(&pr); peak = (unsigned) pr.max; }
#endif
    outf("\x01" "D %d %u %u %u %u %u %u %u %u\n", rc, (unsigned) ms, st.total, st.used, st.free, st.fragmentation, pool_touched_words() * 4, peak,
         (unsigned) board_stack_free());
}

/* Start a fresh VM over the whole pool, one task per program, run until every task ends. */
static void run_programs(const uint8_t *const *progs, unsigned n)
{
    int rc = 0;
    static int inited;
    if (inited) mrbc_cleanup();                   /* a second VM in the same boot: drop the symbol table and the old pool first */
    inited = 1;
    mrbc_init(gPool, POOL_BYTES);
    board_classes_init();
    for (unsigned i = 0; i < n; i++) {
        if (!mrbc_create_task(progs[i], NULL)) { rc = -2; break; }
    }
#ifdef MRBC_USE_ALLOC_PROF
    mrbc_alloc_start_profiling();
#endif
    uint32_t t0 = board_millis();
    if (rc == 0) rc = mrbc_run();
    report_done(rc, board_millis() - t0);
}

static int read_line(char *b, unsigned max)
{
    unsigned n = 0;
    for (;;) {
        int c = board_getc_wait();
        if (c == '\n') { b[n] = 0; return (int) n; }
        if (c != '\r' && n < max - 1) b[n++] = (char) c;
    }
}

static void protocol(void)
{
    char line[48];
    for (;;) {
        int c = board_getc_wait();
        if (c != 0x01) continue;                    /* anything else is not for us */
        read_line(line, sizeof line);
        switch (line[0]) {
        case 'T': {
            unsigned n = (unsigned) strtoul(line + 1, NULL, 10), off = (gProgUsed + 7u) & ~7u;
            if (gProgCount >= MAX_PROGS || off + n > PROG_BYTES) {
                for (unsigned i = 0; i < n; i++) (void) board_getc_wait();
                outf("\x01K -1 %u\n", PROG_BYTES - gProgUsed); break;
            }
            for (unsigned i = 0; i < n; i++) gProg[off + i] = (uint8_t) board_getc_wait();
            gProgOff[gProgCount] = off; gProgUsed = off + n;
            outf("\x01K %u %u\n", gProgCount++, PROG_BYTES - gProgUsed);
            break; }
        case 'G': {
            const uint8_t *p[MAX_PROGS];
            for (unsigned i = 0; i < gProgCount; i++) p[i] = gProg + gProgOff[i];
            run_programs(p, gProgCount);
            gProgCount = 0; gProgUsed = 0;
            break; }
        case 'B': {
            unsigned k = (unsigned) strtoul(line + 1, NULL, 10);
            if (k < PROGS_COUNT) { const uint8_t *p[1] = { progs[k].code }; run_programs(p, 1); } else outf("\x01" "D -3 0 0 0 0 0 0 0 0\n");
            break; }
        case 'H':
            outf("\x01H pool=%u prog_buf=%u stack_free=%u\n", POOL_BYTES, PROG_BYTES, (unsigned) board_stack_free()); break;
        case 'R':
            while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) { }
            NVIC_SystemReset();
        }
    }
}

int main(void)
{
    board_init();
    board_stack_paint();
    for (uint32_t *p = (uint32_t *) gPool; p < (uint32_t *) (gPool + POOL_BYTES); p++) *p = PAINT;
    out("\r\nmruby/c " MRUBYC_VER " (mruby " MRUBY_VER " bytecode) on the LP-MSPM0L2228 (Cortex-M0+, 32 MHz)\r\n");
    outf("\x01S %u\n", (unsigned) board_millis());
    { const uint8_t *p[1] = { progs[0].code }; run_programs(p, 1); }      /* the boot program, linked into flash */
    out("\x01Y\n");
    protocol();
}
