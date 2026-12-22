// IOMUX_ERR_02, second probe for the LP-MSPM0G3507: IOMUX reads mixed with IOMUX writes and with reads of other registers.
// board/main.c only reads; this one does what a driver does when it reconfigures a pin (Embassy issue 7493).
// It writes PINCM30 (PB13) and PINCM31 (PB14), spare header pins, always with PC = 0, so neither pin is connected to a function.
// Prints one text block per round on UART0 (PA10) at 115200, forever.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"

#define IA 29u        // PINCM30, PB13
#define IB 30u        // PINCM31, PB14
#define N 1000000u    // loop count per test
#define NPAT 8u
#define NBAD 6u

// PF, pull-up or pull-down (never both), input enable, hysteresis, Hi-Z, inversion, wake bits. Bit 7 (PC) is 0 in every pattern.
static const uint32_t pat[NPAT] = { 0x1E0E003Fu, 0x00000000u, 0x00040001u, 0x02020001u, 0x04080001u, 0x1A000015u, 0x0406002Au, 0x00010000u };
static uint32_t expA[NPAT], expB0;

static volatile uint32_t *const pincm = (volatile uint32_t *) &IOMUX->SECCFG.PINCM[0];
static volatile uint32_t *const control = (volatile uint32_t *) &GPIOA->DOE31_0;
static volatile uint32_t *const other = (volatile uint32_t *) &GPIOB->DIN31_0;

typedef struct { uint32_t reads, bad, shown, got[NBAD], want[NBAD]; } Stat;
static void note(Stat *s, uint32_t got, uint32_t want) { s->bad++; if (s->shown < NBAD) { s->got[s->shown] = got; s->want[s->shown] = want; s->shown++; } }

static void put(const char *s) { while (*s) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) *s++); }
static void uart_idle(void) { while (DL_UART_Main_isBusy(UART_0_INST)) { } }
static void slow(void) {
#if CPUCLK_FREQ > 40000000
    uart_idle(); DL_SYSCTL_switchMCLKfromHSCLKtoSYSOSC();
#endif
}
static void fast(void) {
#if CPUCLK_FREQ > 40000000
    DL_SYSCTL_switchMCLKfromSYSOSCtoHSCLK(DL_SYSCTL_HSCLK_SOURCE_SYSPLL);
#endif
}
static uint32_t maj3(uint32_t i) { uint32_t a = pincm[i], b = pincm[i], c = pincm[i]; return (a == b || a == c) ? a : b; }
static void line(const char *name, const Stat *s) {
    char buf[120];
    snprintf(buf, sizeof buf, "TEST %s reads=%lu bad=%lu\r\n", name, (unsigned long) s->reads, (unsigned long) s->bad); put(buf);
    for (uint32_t k = 0; k < s->shown; k++) { snprintf(buf, sizeof buf, "  BADVAL %s got=0x%08lX want=0x%08lX\r\n", name, (unsigned long) s->got[k], (unsigned long) s->want[k]); put(buf); }
}

int main(void) {
    SYSCFG_DL_init();
    char buf[160];
    uint32_t round = 0;
    // expected read-back of every pattern, taken at 32 MHz
    slow();
    for (uint32_t k = 0; k < NPAT; k++) { pincm[IA] = pat[k]; expA[k] = maj3(IA); }
    pincm[IB] = 0; expB0 = maj3(IB);
    uint32_t cref = *control;
    fast();
    snprintf(buf, sizeof buf, "\r\nIOMUX-PROBE2 cpuclk=%lu\r\n", (unsigned long) CPUCLK_FREQ); put(buf);
    snprintf(buf, sizeof buf, "DEVICEID=0x%08lX VERSION=%lu CLKSTATUS=0x%08lX\r\n", (unsigned long) FACTORYREGION->DEVICEID,
             (unsigned long) (FACTORYREGION->DEVICEID >> 28), (unsigned long) SYSCTL->SOCLOCK.CLKSTATUS); put(buf);
    for (uint32_t k = 0; k < NPAT; k++) { snprintf(buf, sizeof buf, "EXP %lu wrote=0x%08lX reads=0x%08lX\r\n", (unsigned long) k, (unsigned long) pat[k], (unsigned long) expA[k]); put(buf); }
    for (;;) {
        round++;
        snprintf(buf, sizeof buf, "ROUND %lu\r\n", (unsigned long) round); put(buf);
        Stat s;
        // two registers with nearly opposite bits, read in turn
        memset(&s, 0, sizeof s); pincm[IA] = pat[0]; pincm[IB] = 0;
        for (uint32_t n = 0; n < N; n++) { uint32_t a = pincm[IA], b = pincm[IB]; s.reads += 2; if (a != expA[0]) note(&s, a, expA[0]); if (b != expB0) note(&s, b, expB0); }
        line("altcomp", &s);
        // write a pattern, read it straight back
        memset(&s, 0, sizeof s);
        for (uint32_t n = 0; n < N; n++) { uint32_t k = n & (NPAT - 1); pincm[IA] = pat[k]; uint32_t v = pincm[IA]; s.reads++; if (v != expA[k]) note(&s, v, expA[k]); }
        line("write-read", &s);
        // read, compare with a software copy, change one bit in the copy, write the copy: the read-then-write order of a driver's modify()
        memset(&s, 0, sizeof s);
        {
            uint32_t m = expA[2], w = expA[0] & 0x1F0E0000u, bit = 1u << 17; pincm[IA] = pat[2];   // w: the config bits this pin implements, without pull-down
            for (uint32_t n = 0; n < N; n++) {
                uint32_t v = pincm[IA]; s.reads++; if (v != m) note(&s, v, m);
                do { bit = (bit << 1) ? (bit << 1) : 1u; } while (!(bit & w));
                m ^= bit; pincm[IA] = m;
            }
            slow(); uint32_t fin = maj3(IA); fast();
            line("rmw", &s);
            snprintf(buf, sizeof buf, "  RMW final=0x%08lX copy=0x%08lX %s\r\n", (unsigned long) fin, (unsigned long) m, fin == m ? "same" : "DIFFERENT"); put(buf);
        }
        // a read of another peripheral's register, then the IOMUX read
        memset(&s, 0, sizeof s); pincm[IA] = pat[0]; pincm[IB] = 0;
        {
            volatile uint32_t sink;
            for (uint32_t n = 0; n < N; n++) { sink = *other; uint32_t a = pincm[IA]; sink = *control; uint32_t b = pincm[IB]; s.reads += 2; if (a != expA[0]) note(&s, a, expA[0]); if (b != expB0) note(&s, b, expB0); }
            (void) sink;
        }
        line("after-gpio", &s);
        // the advisory's workaround 3: interrupts off, read two times, use the second. First and second reads are counted apart.
        {
            Stat f, g; memset(&f, 0, sizeof f); memset(&g, 0, sizeof g);
            volatile uint32_t sink;
            for (uint32_t n = 0; n < N; n++) {
                uint32_t i = (n & 1) ? IA : IB, want = (n & 1) ? expA[0] : expB0;
                sink = *other;
                __disable_irq(); uint32_t d = pincm[i]; uint32_t v = pincm[i]; __enable_irq();
                f.reads++; g.reads++; if (d != want) note(&f, d, want); if (v != want) note(&g, v, want);
            }
            (void) sink;
            line("twice-first", &f); line("twice-second", &g);
        }
        {
            uint32_t bad = 0, first = 0;
            for (uint32_t n = 0; n < 2 * N; n++) { uint32_t v = *control; if (v != cref) { if (!bad) first = v; bad++; } }
            snprintf(buf, sizeof buf, "TEST control-GPIOA-DOE reads=%lu bad=%lu first=0x%08lX\r\n", (unsigned long) (2 * N), (unsigned long) bad, (unsigned long) first); put(buf);
        }
        pincm[IA] = 0; pincm[IB] = 0;
        put("ENDROUND\r\n");
        DL_GPIO_togglePins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
    }
}
