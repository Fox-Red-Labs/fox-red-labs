/*
 * ST0 test for the RT-Thread port on the LAUNCHXL-F2800137: does each thread keep its own ST0 mode bits (OVM, SXM, PM, TC)
 * across context switches and interrupts, and what ST0 does a NEW thread start with?
 * Built only with --define=FRL_ST0TEST=1 (build.sh ST0TEST=1). Two images differ only in libcpu/ti-dsp/c28x/cpuport.c:
 * upstream's rt_hw_stack_init (ST0 = 0 in a new thread's first frame) against the port's (ST0 = 0x0080).
 * There is no shell and no main thread: rt_application_init is replaced by st0_boot, which starts
 *   rep      priority 1  prints a line each second
 *   spawn    priority 2  creates a short thread every ~2 ticks; the child records its ST0 at its first instruction
 *   soakA/B/C priority 4, time slice 1 tick: each runs an assembly worker with its own mode bits, 2000 checks per call
 * and CPU timer 0 interrupts at ISR_HZ with an assembly handler that changes every mode bit before IRET.
 * Every thread starts in assembly (st0_entry_shim), so that a wrong first-frame ST0 is recorded before any compiled code runs.
 */
#include <rtthread.h>
#include <rthw.h>
#include "hw.h"

#ifndef ISR_HZ
#define ISR_HZ 10000UL
#endif
#define BOOTMASK 0x0383u

extern unsigned int rt_hw_get_st0(void);
extern void st0_entry_shim(void *p);
extern unsigned int st0_workA(unsigned int n);
extern unsigned int st0_workB(unsigned int n);
extern unsigned int st0_workC(unsigned int n);
extern void st0_isr(void);
volatile unsigned long st0_isr_count;

struct rec { unsigned int st0; unsigned int pad; unsigned long prod, sxm, ovm; };   /* layout written by st0_entry_shim */
static struct rec rrep, rspawn, rsoak[3], rchild;
static volatile unsigned int child_done;

static unsigned int boot_st0;
static unsigned long exp_prod, exp_sxm, exp_ovm;

/* what each soak thread has done */
static volatile unsigned long pause_until;      /* tick until which the soak threads sleep, so that the idle thread can free finished threads */
static volatile unsigned long calls[3], errs[3], leaks[3], spans[3];
/* spawner */
static volatile unsigned long spawned, bad_total, bad_st0, bad_prod, bad_sxm, bad_ovm, spawn_fail, last_bad_st0;

static unsigned long expect_prod(unsigned int st0)
{
    unsigned int pm = (st0 >> 7) & 7u;
    long p = 21000L;
    if (pm == 0) return (unsigned long)(p << 1);
    if (pm == 1) return (unsigned long)p;
    return (unsigned long)(p >> (pm - 1));
}

static int rec_bad(const struct rec *r)
{
    int bad = 0;
    if ((r->st0 & BOOTMASK) != (boot_st0 & BOOTMASK)) { bad = 1; bad_st0++; last_bad_st0 = r->st0; }
    if (r->prod != exp_prod) { bad = 1; bad_prod++; }
    if (r->sxm != exp_sxm) { bad = 1; bad_sxm++; }
    if (r->ovm != exp_ovm) { bad = 1; bad_ovm++; }
    return bad;
}

void st0_c_entry(void *p)          /* reached from st0_entry_shim; the shim has restored the compiler's modes */
{
    struct rec *r = (struct rec *)p;
    if (r == &rchild) { child_done = 1; return; }
    if (r == &rrep)
    {
        unsigned long t;
        int k;
        rt_thread_mdelay(50);
        {
            static const char *nm[5] = { "rep", "spawn", "soakA", "soakB", "soakC" };
            const struct rec *rr[5];
            rr[0] = &rrep; rr[1] = &rspawn; rr[2] = &rsoak[0]; rr[3] = &rsoak[1]; rr[4] = &rsoak[2];
            for (k = 0; k < 5; k++)
                rt_kprintf("E %s entry st0=0x%04x prod=%lu sxm=0x%08lx ovm=0x%08lx %s\n", nm[k], rr[k]->st0, rr[k]->prod, rr[k]->sxm, rr[k]->ovm,
                           ((rr[k]->st0 & BOOTMASK) == (boot_st0 & BOOTMASK) && rr[k]->prod == exp_prod && rr[k]->sxm == exp_sxm && rr[k]->ovm == exp_ovm) ? "OK" : "BAD");
        }
        for (;;)
        {
            t = rt_tick_get() / RT_TICK_PER_SECOND;
            rt_kprintf("T t=%lu isr=%lu\n", t, st0_isr_count);
            for (k = 0; k < 3; k++)
                rt_kprintf("%c calls=%lu err=%lu leak=%lu span=%lu\n", 'A' + k, calls[k], errs[k], leaks[k], spans[k]);
            rt_kprintf("S spawned=%lu bad=%lu st0=%lu prod=%lu sxm=%lu ovm=%lu fail=%lu\n", spawned, bad_total, bad_st0, bad_prod, bad_sxm, bad_ovm, spawn_fail);
            pause_until = rt_tick_get() + 150;
            rt_thread_mdelay(1000);
        }
    }
    if (r == &rspawn)
    {
        for (;;)
        {
            rt_thread_t c;
            child_done = 0;
            c = rt_thread_create("child", st0_entry_shim, &rchild, 256, 3, 2);
            if (c == RT_NULL) { spawn_fail++; rt_thread_mdelay(5); continue; }
            rchild.st0 = 0xFFFFu;                                 /* a child that never ran would show this */
            rt_thread_startup(c);
            while (!child_done) rt_thread_mdelay(1);
            spawned++;
            if (rec_bad(&rchild)) bad_total++;
            rt_thread_mdelay(1);
        }
    }
    {   /* soak thread A, B or C */
        int i = (int)(r - rsoak);
        unsigned int e;
        unsigned long t0;
        for (;;)
        {
            while (rt_tick_get() < pause_until) rt_thread_mdelay(10);
            t0 = rt_tick_get();
            e = (i == 0) ? st0_workA(2000) : (i == 1) ? st0_workB(2000) : st0_workC(2000);
            errs[i] += e;
            if ((rt_hw_get_st0() & BOOTMASK) != (boot_st0 & BOOTMASK)) leaks[i]++;
            if (rt_tick_get() != t0) spans[i]++;
            calls[i]++;
            if ((calls[i] & 15u) == 0) rt_thread_mdelay(1);     /* lets the idle thread run: it frees finished threads */
        }
    }
}

#ifdef ST0_DIRECT
/* No assembly shim: a plain C entry, as every RT-Thread thread has. Prints the long a sign-extended int gives (0xFFFFFFFF: compiled code sets SXM itself) and ST0. */
static void direct_entry(void *p)
{
    volatile int v = -1;
    long l = v;
    unsigned int st0 = rt_hw_get_st0();
    (void)p;
    rt_kprintf("D direct C entry: st0=0x%04x int -1 as long = 0x%08lx %s\n", st0, (unsigned long)l,
               ((st0 & BOOTMASK) == (boot_st0 & BOOTMASK) && l == -1L) ? "OK" : "BAD");
    for (;;) rt_thread_mdelay(1000);
}
#endif

static void start(const char *name, struct rec *r, rt_uint32_t stack, rt_uint8_t prio, rt_uint32_t slice)
{
    rt_thread_t t = rt_thread_create(name, st0_entry_shim, r, stack, prio, slice);
    r->st0 = 0xFFFFu;
    if (t) rt_thread_startup(t);
}

void st0_boot(void)                 /* called from rt_application_init, before the scheduler runs, in the start-up context */
{
    boot_st0 = rt_hw_get_st0();
    exp_prod = expect_prod(boot_st0);
    exp_sxm = (boot_st0 & 1u) ? 0xFFFFFFFFUL : 0x0000FFFFUL;
    exp_ovm = (boot_st0 & 2u) ? 0x7FFFFFFFUL : 0x80000000UL;
    rt_kprintf("ST0TEST boot_st0=0x%04x expect prod=%lu sxm=0x%08lx ovm=0x%08lx isr_hz=%lu\n", boot_st0, exp_prod, exp_sxm, exp_ovm, (unsigned long)ISR_HZ);
    start("rep", &rrep, 640, 1, 2);
#ifdef ST0_DIRECT
    { rt_thread_t d = rt_thread_create("direct", direct_entry, RT_NULL, 512, 2, 2); if (d) rt_thread_startup(d); }
    return;
#endif
    start("spawn", &rspawn, 384, 2, 2);
    start("soakA", &rsoak[0], 384, 4, 1);
    start("soakB", &rsoak[1], 384, 4, 1);
    start("soakC", &rsoak[2], 384, 4, 1);
    hw_timer0_start(ISR_HZ, st0_isr);
}
