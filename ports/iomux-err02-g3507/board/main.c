// IOMUX_ERR_02 probe for the LP-MSPM0G3507 (MSPM0G350x errata sheet: IOMUX register reads may return
// incorrect values when the CPU clock is above 40 MHz).
// Reads the IOMUX pin-control registers many times and counts reads that differ from a reference read, then repeats with the errata's
// workarounds. Prints one text block per round on UART0 (PA10) at 115200 and starts the next round, forever.
// Nothing here writes an IOMUX register after SYSCFG_DL_init(), so the reads see the same values every time.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"

#define NREG 60u            // PINCM1..PINCM60: every pin of the 64-pin package; PA10 and PA11 (PINCM21, PINCM22) are the UART pins, PA0 is the LED
#define NSMALL 16u          // the first 16 registers, scanned by the first test
#define PASSES 30000u       // passes over the registers: 1.8 million reads per test over 60 registers
#define BACK2BACK 1000000u  // reads of one register in a row
#define NBAD 6u

static uint32_t ref[NREG];

static void put(const char *s) { while (*s) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) *s++); }
static void uart_idle(void) { while (DL_UART_Main_isBusy(UART_0_INST)) { } }

static volatile uint32_t *const pincm = (volatile uint32_t *) &IOMUX->SECCFG.PINCM[0];
static volatile uint32_t *const control = (volatile uint32_t *) &GPIOA->DOE31_0;   // GPIO output-enable register: static after init

typedef struct { uint32_t reads, bad, shown, vals[NBAD], idx[NBAD], regbad[NREG]; } Stat;

static void note(Stat *s, uint32_t i, uint32_t v) {
    s->bad++; s->regbad[i]++;
    if (s->shown < NBAD) { s->vals[s->shown] = v; s->idx[s->shown] = i; s->shown++; }
}

// plain reads, every register in turn
static void scan(Stat *s, volatile uint32_t *base, const uint32_t *want, uint32_t n, uint32_t passes, int traffic) {
    for (uint32_t p = 0; p < passes; p++)
        for (uint32_t i = 0; i < n; i++) {
            if (traffic && !DL_UART_Main_isTXFIFOFull(UART_0_INST)) DL_UART_Main_transmitData(UART_0_INST, (uint8_t) '.');
            uint32_t v = base[i];
            s->reads++;
            if (v != want[i]) note(s, i, v);
        }
}
// the same register again and again
static void back2back(Stat *s, uint32_t i) {
    for (uint32_t n = 0; n < BACK2BACK; n++) { uint32_t v = pincm[i]; s->reads++; if (v != ref[i]) note(s, i, v); }
}
// four registers per instruction (LDM), the way a compiler copies a block
static void ldm4(Stat *s) {
    for (uint32_t p = 0; p < PASSES; p++)
        for (uint32_t i = 0; i + 4 <= NREG; i += 4) {
            const volatile uint32_t *q = &pincm[i];
            register uint32_t a __asm("r0"), b __asm("r1"), c __asm("r2"), d __asm("r3");   // LDM fills registers in number order
            __asm volatile("ldm %4!, {%0, %1, %2, %3}" : "=&l"(a), "=&l"(b), "=&l"(c), "=&l"(d), "+l"(q) : : "memory");
            s->reads += 4;
            if (a != ref[i]) note(s, i, a);
            if (b != ref[i + 1]) note(s, i + 1, b);
            if (c != ref[i + 2]) note(s, i + 2, c);
            if (d != ref[i + 3]) note(s, i + 3, d);
        }
}
// workaround 3 in the issue: read three times, take the value two of them agree on
static void vote(Stat *s, uint32_t *nomajority) {
    for (uint32_t p = 0; p < PASSES; p++)
        for (uint32_t i = 0; i < NREG; i++) {
            uint32_t a = pincm[i], b = pincm[i], c = pincm[i], v;
            if (a == b || a == c) v = a; else if (b == c) v = b; else { v = a; (*nomajority)++; }
            s->reads++;
            if (v != ref[i]) note(s, i, v);
        }
}
static void line(const char *name, const Stat *s) {
    char buf[120];
    snprintf(buf, sizeof buf, "TEST %s reads=%lu bad=%lu\r\n", name, (unsigned long) s->reads, (unsigned long) s->bad); put(buf);
    for (uint32_t k = 0; k < s->shown; k++) {
        snprintf(buf, sizeof buf, "  BADVAL %s reg=PINCM%lu got=0x%08lX want=0x%08lX\r\n", name, (unsigned long) (s->idx[k] + 1),
                 (unsigned long) s->vals[k], (unsigned long) ref[s->idx[k]]); put(buf);
    }
    if (s->bad) {
        put("  REGBAD "); put(name);
        for (uint32_t i = 0; i < NREG; i++) { snprintf(buf, sizeof buf, " %lu", (unsigned long) s->regbad[i]); put(buf); }
        put("\r\n");
    }
}

int main(void) {
    SYSCFG_DL_init();
    char buf[120];
    uint32_t round = 0;
    uint32_t cref[1] = { *control };   // control register reference
    // The reference values. With the CPU at 40 MHz or below (the 32 MHz image) a plain read is trusted. In the 80 MHz image the CPU
    // is switched to SYSOSC for the reference reads, as the errata sheet's workaround 2 says, and switched back.
#if CPUCLK_FREQ > 40000000
    uart_idle();
    DL_SYSCTL_switchMCLKfromHSCLKtoSYSOSC();
#endif
    for (uint32_t i = 0; i < NREG; i++) {   // majority of 9 reads, so one odd read cannot become the reference
        uint32_t a[9]; for (int k = 0; k < 9; k++) a[k] = pincm[i];
        uint32_t best = a[0], bc = 0;
        for (int k = 0; k < 9; k++) { uint32_t c = 0; for (int m = 0; m < 9; m++) c += (a[m] == a[k]); if (c > bc) { bc = c; best = a[k]; } }
        ref[i] = best;
    }
    cref[0] = *control;
#if CPUCLK_FREQ > 40000000
    DL_SYSCTL_switchMCLKfromSYSOSCtoHSCLK(DL_SYSCTL_HSCLK_SOURCE_SYSPLL);
#endif
    snprintf(buf, sizeof buf, "\r\nIOMUX-PROBE cpuclk=%lu\r\n", (unsigned long) CPUCLK_FREQ); put(buf);
    snprintf(buf, sizeof buf, "CLKSTATUS=0x%08lX\r\n", (unsigned long) SYSCTL->SOCLOCK.CLKSTATUS); put(buf);
    snprintf(buf, sizeof buf, "REF PINCM1=0x%08lX PINCM21=0x%08lX PINCM22=0x%08lX PINCM60=0x%08lX\r\n", (unsigned long) ref[0], (unsigned long) ref[20], (unsigned long) ref[21], (unsigned long) ref[59]); put(buf);
    for (;;) {
        round++;
        snprintf(buf, sizeof buf, "ROUND %lu\r\n", (unsigned long) round); put(buf);
        static Stat s;
        memset(&s, 0, sizeof s); scan(&s, pincm, ref, NSMALL, 100000u, 0); line("plain16", &s);
        memset(&s, 0, sizeof s); scan(&s, pincm, ref, NREG, PASSES, 0); line("plain60", &s);
        memset(&s, 0, sizeof s); scan(&s, pincm, ref, NREG, PASSES, 1); uart_idle(); put("\r\n"); line("plain60-uart-busy", &s);
        memset(&s, 0, sizeof s); back2back(&s, 20); line("back2back-PINCM21", &s);
        memset(&s, 0, sizeof s); ldm4(&s); line("ldm4", &s);
        memset(&s, 0, sizeof s); { uint32_t nm = 0; vote(&s, &nm); line("vote3", &s); snprintf(buf, sizeof buf, "  NOMAJORITY vote3 %lu\r\n", (unsigned long) nm); put(buf); }
        {   // control: a register outside the IOMUX, same read count
            uint32_t bad = 0, first = 0;
            for (uint32_t n = 0; n < PASSES * NREG; n++) { uint32_t v = *control; if (v != cref[0]) { if (!bad) first = v; bad++; } }
            snprintf(buf, sizeof buf, "TEST control-GPIOA-DOE reads=%lu bad=%lu first=0x%08lX\r\n", (unsigned long) (PASSES * NREG), (unsigned long) bad, (unsigned long) first); put(buf);
        }
#if CPUCLK_FREQ > 40000000
        // errata workaround 2: MCLK from SYSOSC while the IOMUX is read; nothing is sent on the UART meanwhile
        uart_idle();
        DL_SYSCTL_switchMCLKfromHSCLKtoSYSOSC();
        memset(&s, 0, sizeof s); scan(&s, pincm, ref, NREG, PASSES, 0);
        DL_SYSCTL_switchMCLKfromSYSOSCtoHSCLK(DL_SYSCTL_HSCLK_SOURCE_SYSPLL);
        line("workaround2", &s);
        // the case in the issue: reads right after the clock is switched back to the PLL (2,000 switches; after each, 64 reads of each of 4 registers)
        uart_idle();
        {
            Stat t; memset(&t, 0, sizeof t);
            static const uint8_t pick[4] = { 0, 20, 21, 40 };
            for (uint32_t n = 0; n < 2000; n++) {
                DL_SYSCTL_switchMCLKfromHSCLKtoSYSOSC();
                DL_SYSCTL_switchMCLKfromSYSOSCtoHSCLK(DL_SYSCTL_HSCLK_SOURCE_SYSPLL);
                for (uint32_t k = 0; k < 64; k++)
                    for (uint32_t j = 0; j < 4; j++) { uint32_t v = pincm[pick[j]]; t.reads++; if (v != ref[pick[j]]) note(&t, pick[j], v); }
            }
            line("after-switch", &t);
        }
#endif
        put("ENDROUND\r\n");
        DL_GPIO_togglePins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
    }
}
