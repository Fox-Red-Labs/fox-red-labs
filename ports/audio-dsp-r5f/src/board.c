/* Board layer: start-up, console, PMU, calibration, timing loop. See board.h. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include <kernel/dpl/HwiP.h>
#include <kernel/dpl/TimerP.h>
#include <drivers/soc.h>
#include <drivers/sciclient.h>

#define UART0        0x02800000u
#define U_RHR        (*(volatile uint32_t *)(UART0 + 0x00))
#define U_LSR        (*(volatile uint32_t *)(UART0 + 0x14))
#define TIMER10_BASE 0x024A0000u
#define TIMER10_CLKSEL 0x430081D8u
#define T_TCLR(b)    (*(volatile uint32_t *)((b) + 0x38u))
#define T_TCRR(b)    (*(volatile uint32_t *)((b) + 0x3Cu))
#define T_TLDR(b)    (*(volatile uint32_t *)((b) + 0x40u))

char obuf[512];
static void uart_put(char c) { while (!(U_LSR & 0x20u)) { } U_RHR = (uint32_t)(unsigned char)c; }
void say(const char *s) { for (; *s; s++) { if (*s == '\n') uart_put('\r'); uart_put(*s); } }

static void pmu_init(void) {
  uint32_t v;
  __asm__ volatile("mrc p15, 0, %0, c9, c12, 0" : "=r"(v));
  v |= 5u; v &= ~8u;                                   /* E = 1, reset cycle counter, D = 0 (count every cycle) */
  __asm__ volatile("mcr p15, 0, %0, c9, c12, 0" :: "r"(v));
  v = 0x80000000u;
  __asm__ volatile("mcr p15, 0, %0, c9, c12, 1" :: "r"(v)); /* PMCNTENSET: cycle counter on */
}
void interrupts_off(void) { __asm__ volatile("cpsid if" ::: "memory"); }

uint32_t crc32_upd(uint32_t c, const void *pv, int n) {
  const uint8_t *p = (const uint8_t *)pv;
  while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
  return c;
}

static void sort_u32(uint32_t *a, int n) { for (int i = 1; i < n; i++) { uint32_t v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }

uint32_t report_T(const char *name, const char *place, uint32_t *d, int n) {
  uint64_t s = 0; for (int i = 0; i < n; i++) s += d[i];
  sort_u32(d, n);
  SAY("T name=%s place=%s n=%d min=%lu med=%lu max=%lu mean=%lu\n", name, place, n, (unsigned long)d[0], (unsigned long)d[n / 2], (unsigned long)d[n - 1], (unsigned long)(s / (uint32_t)n));
  return d[n / 2];
}

uint32_t bench_run(const char *name, const char *place, int warm, int n, bfn pre, bfn fn, void *arg) {
  static uint32_t d[MAXIT];
  if (n > MAXIT) n = MAXIT;
  for (int i = 0; i < warm; i++) { if (pre) pre(arg); fn(arg); }
  for (int i = 0; i < n; i++) {
    if (pre) pre(arg);
    __asm__ volatile("dsb; isb" ::: "memory");
    uint32_t t0 = pmu();
    fn(arg);
    uint32_t t1 = pmu();
    d[i] = t1 - t0;
  }
  return report_T(name, place, d, n);
}

void dump_words(const char *name, const uint32_t *w, int n) {
  SAY("OUT %s %d\n", name, n);
  for (int i = 0; i < n; i += 8) {
    char *p = obuf; *p++ = 'O'; 
    for (int k = i; k < i + 8 && k < n; k++) p += snprintf(p, 16, " %08lx", (unsigned long)w[k]);
    *p++ = '\n'; *p = 0; say(obuf);
  }
  SAY("OUTEND %s\n", name);
}
void dump_s16(const char *name, const int16_t *w, int n) {
  SAY("OUT %s %d\n", name, n);
  for (int i = 0; i < n; i += 16) {
    char *p = obuf; *p++ = 'O';
    for (int k = i; k < i + 16 && k < n; k++) p += snprintf(p, 8, " %04x", (unsigned)(uint16_t)w[k]);
    *p++ = '\n'; *p = 0; say(obuf);
  }
  SAY("OUTEND %s\n", name);
}

static void timer10_start(void) {
  SOC_moduleClockEnable(TISCI_DEV_TIMER10, 1);
  SOC_controlModuleUnlockMMR(SOC_DOMAIN_ID_MAIN, 2);
  *(volatile uint32_t *)TIMER10_CLKSEL = 0u;           /* 0 = HFOSC0, 25 MHz */
  SOC_controlModuleLockMMR(SOC_DOMAIN_ID_MAIN, 2);
  T_TCLR(TIMER10_BASE) = 0; T_TLDR(TIMER10_BASE) = 0; T_TCRR(TIMER10_BASE) = 0;
  T_TCLR(TIMER10_BASE) = 3;                            /* ST | AR: free running, 32 bit, wraps after 171 s */
}

static void spin(uint32_t n) { __asm__ volatile("1: subs %0, %0, #1\n bne 1b" : "+r"(n) :: "cc"); }
static void chain1000(void *a) { (void)a; __asm__ volatile(
  "mov r0, #0\n .rept 1000\n add r0, r0, #1\n .endr\n" ::: "r0", "cc"); }
__attribute__((target("arm"))) static void chain1000a(void *a) { (void)a; __asm__ volatile(
  "mov r0, #0\n .rept 1000\n add r0, r0, #1\n .endr\n" ::: "r0", "cc"); }
static void chain100(void *a) { (void)a; __asm__ volatile(
  "mov r0, #0\n .rept 100\n add r0, r0, #1\n .endr\n" ::: "r0", "cc"); }
static void chain1000t_al(void *a) { (void)a; __asm__ volatile(
  "mov r0, #0\n .p2align 2\n .rept 1000\n add r0, r0, #1\n .endr\n" ::: "r0", "cc"); }
static void chain1000t_s(void *a) { (void)a; __asm__ volatile(
  "mov r0, #0\n .p2align 2\n .rept 1000\n adds r0, r0, #1\n .endr\n" ::: "r0", "cc"); }
__attribute__((target("arm"))) static void fadd1000(void *a) { (void)a; __asm__ volatile(
  "vmov.f32 s0, #1.0\n vmov.f32 s1, #1.0\n .rept 1000\n vadd.f32 s0, s0, s1\n .endr\n" ::: "s0", "s1"); }
__attribute__((target("arm"))) static void fmul1000(void *a) { (void)a; __asm__ volatile(
  "vmov.f32 s0, #1.0\n vmov.f32 s1, #1.0\n .rept 1000\n vmul.f32 s0, s0, s1\n .endr\n" ::: "s0", "s1"); }
__attribute__((target("arm"))) static void fmla1000(void *a) { (void)a; __asm__ volatile(
  "vmov.f32 s0, #1.0\n vmov.f32 s1, #1.0\n vmov.f32 s2, #1.0\n .rept 1000\n vmla.f32 s0, s1, s2\n .endr\n" ::: "s0", "s1", "s2"); }
__attribute__((target("arm"))) static void fadd_indep1000(void *a) { (void)a; __asm__ volatile(
  "vmov.f32 s0, #1.0\n vmov.f32 s1, #1.0\n vmov.f32 s2, #1.0\n vmov.f32 s3, #1.0\n .rept 250\n vadd.f32 s0, s0, s1\n vadd.f32 s2, s2, s1\n vadd.f32 s4, s3, s1\n vadd.f32 s5, s3, s1\n .endr\n" ::: "s0", "s1", "s2", "s3", "s4", "s5"); }
__attribute__((target("arm"))) static void dadd1000(void *a) { (void)a; __asm__ volatile(
  "vmov.f64 d0, #1.0\n vmov.f64 d1, #1.0\n .rept 1000\n vadd.f64 d0, d0, d1\n .endr\n" ::: "d0", "d1"); }
__attribute__((target("arm"))) static void dmul1000(void *a) { (void)a; __asm__ volatile(
  "vmov.f64 d0, #1.0\n vmov.f64 d1, #1.0\n .rept 1000\n vmul.f64 d0, d0, d1\n .endr\n" ::: "d0", "d1"); }
__attribute__((target("arm"))) static void dadd_indep1000(void *a) { (void)a; __asm__ volatile(
  "vmov.f64 d0, #1.0\n vmov.f64 d1, #1.0\n vmov.f64 d2, #1.0\n vmov.f64 d3, #1.0\n .rept 250\n vadd.f64 d0, d0, d1\n vadd.f64 d2, d2, d1\n vadd.f64 d4, d3, d1\n vadd.f64 d5, d3, d1\n .endr\n" ::: "d0", "d1", "d2", "d3", "d4", "d5"); }
static void empty(void *a) { (void)a; }
static void spin1m(void *a) { (void)a; spin(1000000u); }

void board_init(const char *image) {
  System_init(); Board_init(); Drivers_open(); Board_driversOpen();
  pmu_init(); timer10_start();
  interrupts_off();
  SAY("\nR5FAUDIO boot image=%s\n", image);
}

void board_calibrate(void) {
  /* empty block: two counter reads */
  bench_run("cal_empty", "ram", 4, 64, 0, empty, 0);
  /* known code: 1000 dependent adds in ARM state, one cycle each when they hit the instruction cache */
  { uint32_t s; __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(s)); SAY("SCTLR=%08lx (I=%d C=%d Z=%d M=%d)\n", (unsigned long)s, !!(s&0x1000), !!(s&4), !!(s&0x800), !!(s&1)); }
  bench_run("cal_chain100", "ram", 4, 32, 0, chain100, 0);
  bench_run("cal_chain1000", "ram", 4, 32, 0, chain1000, 0);
  bench_run("cal_chain1000_thumb_aligned", "ram", 4, 32, 0, chain1000t_al, 0);
  bench_run("cal_chain1000_thumb_adds16", "ram", 4, 32, 0, chain1000t_s, 0);
  bench_run("cal_fadd_chain1000", "ram", 4, 16, 0, fadd1000, 0);
  bench_run("cal_fmul_chain1000", "ram", 4, 16, 0, fmul1000, 0);
  bench_run("cal_fmla_chain1000", "ram", 4, 16, 0, fmla1000, 0);
  bench_run("cal_fadd_independent1000", "ram", 4, 16, 0, fadd_indep1000, 0);
//  bench_run("cal_dadd_chain1000", "ram", 4, 16, 0, dadd1000, 0);
//  bench_run("cal_dmul_chain1000", "ram", 4, 16, 0, dmul1000, 0);
//  bench_run("cal_dadd_independent1000", "ram", 4, 16, 0, dadd_indep1000, 0);
  bench_run("cal_chain1000_arm", "ram", 4, 32, 0, chain1000a, 0);
  /* known loop: 1,000,000 passes of subs+bne */
  bench_run("cal_spin1m", "ram", 1, 8, 0, spin1m, 0);
  /* clock: cycles from the PMU against the 25 MHz timer (a separate crystal-derived time base) over 40 million loop passes */
  uint32_t k0 = T_TCRR(TIMER10_BASE), p0 = pmu();
  spin(40000000u);
  uint32_t p1 = pmu(), k1 = T_TCRR(TIMER10_BASE);
  uint32_t dc = p1 - p0, dk = k1 - k0;
  SAY("CLOCK cycles=%lu timer_ticks_25MHz=%lu cycles_per_tick_x1000=%lu mhz_x1000=%lu\n", (unsigned long)dc, (unsigned long)dk,
      (unsigned long)((uint64_t)dc * 1000u / dk), (unsigned long)((uint64_t)dc * 25000u / dk));
}

uint32_t timer25(void) { return T_TCRR(TIMER10_BASE); }
void board_done(void) { say("DONE\n"); for (;;) { } }
