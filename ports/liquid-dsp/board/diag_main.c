// Slow-block trace image for the LP-AM13E230 (VARIANT=diag): main.c's console plus counters and timing experiments. Not a graded image.
// Host to board, one byte:  'R' run every block once, counters reset first, a snapshot taken at every ld_cycles() call;  'W' print the snapshots;
//  'N' where the 41-tap FIR time goes (loop variants, push, execute);  'P' cycles per call of each soft-double routine and double libm function (256 calls each);  'M' memory experiments (code in flash or RAM_C,
//  data in RAM_S or RAM_C, flash cache on or off);  'F' flash and cache registers;  'I', 'S', 'C' as in main.c.
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include "ld_test.h"
#include "diag.h"
#include <complex.h>
#include "liquid.h"
#ifndef STACKB
#define STACKB 24576
#endif
#ifndef HEAPB
#define HEAPB 65536
#endif
#define UART UART_0_INST
#define NSNAP 40

typedef struct { uint32_t cyc, pn[DG_NPRIM], pc[DG_NPRIM], ln[DG_NLIBM], lc[DG_NLIBM]; } snap_t;
static snap_t snaps[NSNAP];
static unsigned nsnap;

uint32_t ld_cycles(void)
{
    uint32_t c = DWT->CYCCNT;
    if (nsnap < NSNAP) {
        snap_t* s = &snaps[nsnap++];
        s->cyc = c;
        memcpy(s->pn, dg_pn, sizeof dg_pn); memcpy(s->pc, dg_pc, sizeof dg_pc); memcpy(s->ln, dg_ln, sizeof dg_ln); memcpy(s->lc, dg_lc, sizeof dg_lc);
    }
    return c;
}
void ld_puts(const char* s)
{
    while (*s) { while (DL_UART_isTXFIFOFull(UART)) {} DL_UART_transmitData(UART, (uint8_t)*s++); }
}
static inline uint8_t rxb(void) { while (DL_UART_isRXFIFOEmpty(UART)) {} return (uint8_t)DL_UART_receiveData(UART); }
static char b[160];
static void say(const char* f, unsigned a, unsigned c, unsigned d) { snprintf(b, sizeof b, f, a, c, d); ld_puts(b); }

// ---------------------------------------------------------------- memory experiments
#define NT 41
#define REPS 400
typedef float (*dotfn)(const float*, const float*);
__attribute__((noinline)) static float dot_flash(const float* h, const float* x) { float r = 0; for (int i = 0; i < NT; i++) r += h[i] * x[i]; return r; }
__attribute__((noinline, section(".TI.ramfunc"))) static float dot_ram(const float* h, const float* x) { float r = 0; for (int i = 0; i < NT; i++) r += h[i] * x[i]; return r; }
static float hS[NT + 7], xS[NT + 7];
__attribute__((section(".dataC"))) static float hC[NT + 7], xC[NT + 7];
static volatile float sink;
static uint32_t time_dot(dotfn f, const float* h, const float* x)
{
    float a = 0; f(h, x);
    uint32_t t = DWT->CYCCNT;
    for (int k = 0; k < REPS; k++) a += f(h, x + (k & 3));
    uint32_t d = DWT->CYCCNT - t; sink = a;
    return d;
}
// dependent loads: every word holds the address of the next
static uint32_t time_chase(uint32_t* ring, int n)
{
    for (int i = 0; i < n; i++) ring[i] = (uint32_t)&ring[(i + 1) % n];
    volatile uint32_t* p = (volatile uint32_t*)ring;
    uint32_t t = DWT->CYCCNT;
    for (int i = 0; i < 4096; i++) p = (volatile uint32_t*)*p;
    uint32_t d = DWT->CYCCNT - t;
    sink = (float)(uint32_t)p;
    return d;
}
static uint32_t ringS[64];
__attribute__((section(".dataC"))) static uint32_t ringC[64];
static uint32_t time_sum_const(void)   // loads from flash (const table), independent loads
{
    static const float tab[64] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 17 };
    volatile const float* t = tab; float a = 0;
    uint32_t c = DWT->CYCCNT;
    for (int k = 0; k < 64; k++) for (int i = 0; i < 64; i++) a += t[i];
    uint32_t d = DWT->CYCCNT - c; sink = a;
    return d;
}
static void mem_experiments(void)
{
    for (int i = 0; i < NT + 7; i++) { hS[i] = hC[i] = 0.01f * (float)(i + 1); xS[i] = xC[i] = 0.5f - 0.003f * (float)i; }
    unsigned cyc, per100;
    #define PRINT(label) per100 = (unsigned)(((uint64_t)cyc * 100u) / ((uint64_t)REPS * NT)); say("M " label " total=%u per_tap=%u.%02u\n", cyc, per100 / 100, per100 % 100);
    cyc = time_dot(dot_flash, hS, xS); PRINT("dot41 code=flash data=RAM_S cache=on")
    cyc = time_dot(dot_flash, hC, xC); PRINT("dot41 code=flash data=RAM_C cache=on")
    cyc = time_dot(dot_ram, hS, xS);   PRINT("dot41 code=RAM_C data=RAM_S cache=on")
    cyc = time_dot(dot_ram, hC, xC);   PRINT("dot41 code=RAM_C data=RAM_C cache=on")
    uint32_t sv = FRI->FRD_INTF_CTRL;
    FRI->FRD_INTF_CTRL = 0;
    cyc = time_dot(dot_flash, hS, xS); PRINT("dot41 code=flash data=RAM_S cache=off")
    cyc = time_dot(dot_ram, hS, xS);   PRINT("dot41 code=RAM_C data=RAM_S cache=off")
    FRI->FRD_INTF_CTRL = sv;
    say("M chase RAM_S total=%u words=%u x=%u\n", time_chase(ringS, 64), 4096, 0);
    say("M chase RAM_C total=%u words=%u x=%u\n", time_chase(ringC, 64), 4096, 0);
    say("M flash_const_loads total=%u loads=%u x=%u\n", time_sum_const(), 4096, 0);
}

// ---------------------------------------------------------------- where the FIR time goes ('N')
__attribute__((noinline)) static float dot_acc4(const float* h, const float* x)   // four partial sums: what reassociation would give
{ float r0 = 0, r1 = 0, r2 = 0, r3 = 0; int i; for (i = 0; i + 3 < NT; i += 4) { r0 += h[i] * x[i]; r1 += h[i+1] * x[i+1]; r2 += h[i+2] * x[i+2]; r3 += h[i+3] * x[i+3]; }
  for (; i < NT; i++) r0 += h[i] * x[i]; return (r0 + r1) + (r2 + r3); }
__attribute__((noinline)) static float dot_fma(const float* h, const float* x)    // one sum, fused multiply-add
{ float r = 0; for (int i = 0; i < NT; i++) r = __builtin_fmaf(h[i], x[i], r); return r; }
__attribute__((noinline)) static float dot_fma4(const float* h, const float* x)
{ float r0 = 0, r1 = 0, r2 = 0, r3 = 0; int i; for (i = 0; i + 3 < NT; i += 4) { r0 = __builtin_fmaf(h[i], x[i], r0); r1 = __builtin_fmaf(h[i+1], x[i+1], r1); r2 = __builtin_fmaf(h[i+2], x[i+2], r2); r3 = __builtin_fmaf(h[i+3], x[i+3], r3); }
  for (; i < NT; i++) r0 = __builtin_fmaf(h[i], x[i], r0); return (r0 + r1) + (r2 + r3); }
static float hh[NT];
static void fir_breakdown(void)
{
    for (int i = 0; i < NT; i++) hh[i] = 0.01f * (float)(i + 1);
    unsigned per100, cyc; uint32_t t;
    #define PT(label) per100 = (unsigned)(((uint64_t)cyc * 100u) / ((uint64_t)REPS * NT)); say("N " label " total=%u per_tap=%u.%02u\n", cyc, per100 / 100, per100 % 100);
    cyc = time_dot(dot_flash, hS, xS); PT("dot41 serial sum (as liquid's loop)")
    cyc = time_dot(dot_acc4, hS, xS);  PT("dot41 four partial sums")
    cyc = time_dot(dot_fma, hS, xS);   PT("dot41 one sum, fused multiply-add")
    cyc = time_dot(dot_fma4, hS, xS);  PT("dot41 four sums, fused multiply-add")
    firfilt_rrrf q = firfilt_rrrf_create(hh, NT);
    float y = 0, a = 0;
    for (int i = 0; i < 64; i++) firfilt_rrrf_push(q, xS[i % 40]);
    t = DWT->CYCCNT; for (int i = 0; i < 512; i++) firfilt_rrrf_push(q, xS[i % 40]); cyc = DWT->CYCCNT - t;
    say("N firfilt_rrrf_push x512 total=%u per_call=%u x=%u\n", cyc, cyc / 512, 0);
    t = DWT->CYCCNT; for (int i = 0; i < 512; i++) { firfilt_rrrf_execute(q, &y); a += y; } cyc = DWT->CYCCNT - t; sink = a;
    say("N firfilt_rrrf_execute x512 total=%u per_call=%u x=%u\n", cyc, cyc / 512, 0);
    t = DWT->CYCCNT; for (int i = 0; i < 512; i++) { firfilt_rrrf_push(q, xS[i % 40]); firfilt_rrrf_execute(q, &y); a += y; } cyc = DWT->CYCCNT - t; sink = a;
    say("N push+execute x512 total=%u per_call=%u x=%u\n", cyc, cyc / 512, 0);
    firfilt_rrrf_destroy(q);
    dotprod_rrrf dp = dotprod_rrrf_create(hh, NT);
    t = DWT->CYCCNT; for (int i = 0; i < 512; i++) { dotprod_rrrf_execute(dp, xS + (i & 3), &y); a += y; } cyc = DWT->CYCCNT - t; sink = a;
    say("N dotprod_rrrf_execute x512 total=%u per_call=%u x=%u\n", cyc, cyc / 512, 0);
    dotprod_rrrf_destroy(dp);
    liquid_float_complex xc[NT + 4]; for (int i = 0; i < NT + 4; i++) xc[i] = xS[i % 40] + _Complex_I * 0.25f * xS[(i + 1) % 40];
    dotprod_crcf dc = dotprod_crcf_create(hh, NT); liquid_float_complex yc = 0;
    t = DWT->CYCCNT; for (int i = 0; i < 512; i++) { dotprod_crcf_execute(dc, xc + (i & 3), &yc); a += crealf(yc); } cyc = DWT->CYCCNT - t; sink = a;
    say("N dotprod_crcf_execute x512 total=%u per_call=%u x=%u\n", cyc, cyc / 512, 0);
    dotprod_crcf_destroy(dc);
}
static void fri_regs(void)
{
    say("F FRDCNTL=%08x FRD_INTF_CTRL=%08x x=%u\n", (unsigned)FRI->FRDCNTL, (unsigned)FRI->FRD_INTF_CTRL, 0);
    say("F wait_states_read_back=%u x=%u y=%u\n", (unsigned)DL_FRI_getReadWaitStates(), 0, 0);
}

// ---------------------------------------------------------------- cycles per call of the double routines
static volatile double dv[32];
static volatile float fv[32];
static volatile double sd; static volatile float sf;
static void prim_costs(void)
{
    for (int i = 0; i < 32; i++) { dv[i] = 10.0 + 1.37 * i; fv[i] = 10.0f + 1.37f * (float)i; }
    uint32_t t; double a = 0; float f = 0; unsigned d;
    #define TIMEP(NAME, EXPR) a = 0; f = 0; sd = 0; sf = 0; t = DWT->CYCCNT; for (int i = 0; i < 256; i++) { double x = dv[i & 31], y = dv[(i + 1) & 31]; float u = fv[i & 31]; (void)x; (void)y; (void)u; EXPR; } \
        d = DWT->CYCCNT - t; sink = (float)a + f; snprintf(b, sizeof b, "P %s %u\n", NAME, d / 256); ld_puts(b);
    TIMEP("loop_only", sd = 0)
    TIMEP("dadd", a = x + y; sd = a)
    TIMEP("dmul", a = x * y; sd = a)
    TIMEP("ddiv", a = x / y; sd = a)
    TIMEP("f2d", a = (double)u; sd = a)
    TIMEP("d2f", f = (float)x; sd = a)
    TIMEP("log(double)", a = log(x); sd = a)
    TIMEP("log10(double)", a = log10(x); sd = a)
    TIMEP("sqrt(double)", a = sqrt(x); sd = a)
    TIMEP("sin(double)", a = sin(x); sd = a)
    TIMEP("cos(double)", a = cos(x); sd = a)
    TIMEP("logf", f = logf(u); sf = f)
    TIMEP("log10f", f = log10f(u); sf = f)
    TIMEP("expf", f = expf(u * 0.01f); sf = f)
    TIMEP("sqrtf", f = sqrtf(u); sf = f)
    TIMEP("sinf", f = sinf(u); sf = f)
    TIMEP("cosf", f = cosf(u); sf = f)
}
static void dump_snaps(void)
{
    for (unsigned i = 0; i < nsnap; i++) {
        snap_t* s = &snaps[i];
        int p = snprintf(b, sizeof b, "W %u %u", i, (unsigned)s->cyc); ld_puts(b);
        for (int k = 0; k < DG_NPRIM; k++) { p = snprintf(b, sizeof b, " %u:%u", (unsigned)s->pn[k], (unsigned)s->pc[k]); ld_puts(b); }
        ld_puts(" |");
        for (int k = 0; k < DG_NLIBM; k++) { p = snprintf(b, sizeof b, " %u:%u", (unsigned)s->ln[k], (unsigned)s->lc[k]); ld_puts(b); }
        ld_puts("\n"); (void)p;
    }
    ld_puts("W names"); for (int k = 0; k < DG_NPRIM; k++) { ld_puts(" "); ld_puts(dg_pname[k]); } ld_puts(" |");
    for (int k = 0; k < DG_NLIBM; k++) { ld_puts(" "); ld_puts(dg_lname[k]); } ld_puts("\n");
}

extern char __stack, __STACK_END;
#define PAINT 0xA5A5A5A5u
static void stack_paint(void) { uint32_t* p = (uint32_t*)&__stack; for (; (uint32_t)p < __get_MSP() - 64; p++) *p = PAINT; }
static uint32_t stack_hwm(void) { uint32_t* p = (uint32_t*)&__stack; while (*p == PAINT && (uint32_t)p < (uint32_t)&__STACK_END) p++; return (uint32_t)&__STACK_END - (uint32_t)p; }

int main(void)
{
    Device_Init();
    SYSCFG_DL_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    stack_paint();
    for (;;) {
        uint8_t c = rxb();
        if (c == 'R') {
            memset(dg_pn, 0, sizeof dg_pn); memset(dg_pc, 0, sizeof dg_pc); memset(dg_ln, 0, sizeof dg_ln); memset(dg_lc, 0, sizeof dg_lc);
            nsnap = 0;
            ld_run_all();
        } else if (c == 'W') dump_snaps();
        else if (c == 'P') prim_costs();
        else if (c == 'M') mem_experiments();
        else if (c == 'F') fri_regs();
        else if (c == 'N') fir_breakdown();
        else if (c == 'I') { snprintf(b, sizeof b, "I clk=%u stack=%u heap=%u diag\n", (unsigned)CPUCLK_FREQ_HZ, STACKB, HEAPB); ld_puts(b); }
        else if (c == 'S') { snprintf(b, sizeof b, "S stack_hwm=%u of %u\n", (unsigned)stack_hwm(), STACKB); ld_puts(b); }
        else if (c == 'C') { snprintf(b, sizeof b, "C %u\n", (unsigned)DWT->CYCCNT); ld_puts(b); }
        ld_puts("K\n");
    }
}
