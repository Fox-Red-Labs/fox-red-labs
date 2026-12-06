/*
 * Demo application for the RT-Thread port on the LAUNCHXL-F2800137.
 * Two persistent threads, demoA (priority 6) and demoB (priority 3), wait for a job from the shell:
 *   sem_demo [n]   pass a semaphore back and forth n times (default 1000)
 *   mutex_demo     priority inheritance: low-priority demoA holds a mutex, high-priority demoB asks for it, a medium thread competes
 *   yield_bench [n] two equal-priority temporary threads yield n times each; prints CPU cycles per switch
 *   tmr_start ms / tmr_stop   a periodic RT-Thread timer counts its own expiries
 *   tick_now       prints the kernel tick and the CPU cycle counter
 *   rtt_info       heap and thread stack sizes
 * Sizes count 16-bit words (a C28x byte). Values printed with %lu are 32-bit.
 */
#include <rtthread.h>
#include <rthw.h>
#include <stdlib.h>
#include "hw.h"

#define STK_DEMO 384
#define PRIO_A 6
#define PRIO_B 3

static struct rt_thread th_a, th_b;
static rt_uint8_t stk_a[STK_DEMO], stk_b[STK_DEMO];
static struct rt_semaphore job_a, job_b, pp_a, pp_b, done, tdone;
static struct rt_mutex mtx;
static struct rt_semaphore start_b;

enum { JOB_NONE, JOB_SEM, JOB_MUTEX };
static volatile int job;
static volatile unsigned long job_n, passes, cyc0, cyc1;
static volatile int fin;

/* mutex job record */
static volatile int a_prio_before, a_prio_held, a_prio_after, b_got;
static volatile char order[4];
static volatile int order_n;
static void log_order(char c) { rt_base_t l = rt_hw_interrupt_disable(); if (order_n < 3) order[order_n++] = c; rt_hw_interrupt_enable(l); }

static void medium_entry(void *p) { (void)p; log_order('M'); rt_sem_release(&tdone); }

static void run_sem_a(void)
{
    for (;;)
    {
        rt_sem_take(&pp_a, RT_WAITING_FOREVER);
        if (fin) break;
        passes++;
        if (passes >= job_n) { fin = 1; cyc1 = hw_cycles(); rt_sem_release(&pp_b); rt_sem_release(&done); break; }
        rt_sem_release(&pp_b);
    }
}
static void run_sem_b(void)
{
    for (;;)
    {
        rt_sem_take(&pp_b, RT_WAITING_FOREVER);
        if (fin) break;
        passes++;
        if (passes >= job_n) { fin = 1; cyc1 = hw_cycles(); rt_sem_release(&pp_a); rt_sem_release(&done); break; }
        rt_sem_release(&pp_a);
    }
}

static void demoA_entry(void *p)
{
    (void)p;
    for (;;)
    {
        rt_sem_take(&job_a, RT_WAITING_FOREVER);
        if (job == JOB_SEM) run_sem_a();
        else if (job == JOB_MUTEX)
        {
            a_prio_before = RT_SCHED_PRIV(rt_thread_self()).current_priority;
            rt_mutex_take(&mtx, RT_WAITING_FOREVER);
            rt_sem_release(&start_b);                       /* demoB (higher priority) runs now */
            a_prio_held = RT_SCHED_PRIV(rt_thread_self()).current_priority;   /* read after demoB blocked on the mutex */
            log_order('A');
            rt_mutex_release(&mtx);
            a_prio_after = RT_SCHED_PRIV(rt_thread_self()).current_priority;
            rt_sem_release(&tdone);
        }
    }
}

static void demoB_entry(void *p)
{
    (void)p;
    for (;;)
    {
        rt_sem_take(&job_b, RT_WAITING_FOREVER);
        if (job == JOB_SEM) run_sem_b();
        else if (job == JOB_MUTEX)
        {
            rt_thread_t m;
            rt_sem_take(&start_b, RT_WAITING_FOREVER);
            m = rt_thread_create("medium", medium_entry, RT_NULL, 256, 4, 5);
            if (m) rt_thread_startup(m);                   /* priority 4: below demoB, above demoA */
            rt_mutex_take(&mtx, RT_WAITING_FOREVER);       /* blocks: demoA inherits priority 3 */
            b_got = 1;
            log_order('B');
            rt_mutex_release(&mtx);
            rt_sem_release(&tdone);
        }
    }
}

static int cmd_sem_demo(int argc, char **argv)
{
    unsigned long n = (argc > 1) ? (unsigned long)atol(argv[1]) : 1000UL;
    rt_err_t r;
    passes = 0; fin = 0; job_n = n; job = JOB_SEM;
    cyc0 = hw_cycles();
    rt_sem_release(&job_a); rt_sem_release(&job_b);
    rt_sem_release(&pp_a);
    r = rt_sem_take(&done, 20 * RT_TICK_PER_SECOND);
    rt_thread_mdelay(5);
    rt_kprintf("sem_demo: passes=%lu of %lu cycles=%lu cycles_per_pass=%lu %s\n", passes, n, cyc1 - cyc0, (cyc1 - cyc0) / (n ? n : 1), (r == RT_EOK && passes == n) ? "PASS" : "FAIL");
    return 0;
}
MSH_CMD_EXPORT(cmd_sem_demo, sem_demo [n]: two threads pass a semaphore n times);
/* msh names a command after its function: also export under the plain name */
static int sem_demo(int argc, char **argv) { return cmd_sem_demo(argc, argv); }
MSH_CMD_EXPORT(sem_demo, pass a semaphore n times between two threads);

static int mutex_demo(int argc, char **argv)
{
    rt_err_t r;
    (void)argc; (void)argv;
    order_n = 0; order[0] = order[1] = order[2] = '-'; b_got = 0; job = JOB_MUTEX;
    rt_sem_release(&job_a); rt_sem_release(&job_b);
    r = rt_sem_take(&tdone, 5 * RT_TICK_PER_SECOND);
    if (r == RT_EOK) r = rt_sem_take(&tdone, 5 * RT_TICK_PER_SECOND);
    if (r == RT_EOK) r = rt_sem_take(&tdone, 5 * RT_TICK_PER_SECOND);
    rt_kprintf("mutex_demo: demoA prio before=%d held=%d after=%d order=%c%c%c b_got=%d %s\n",
               a_prio_before, a_prio_held, a_prio_after, order[0], order[1], order[2], b_got,
               (r == RT_EOK && a_prio_before == PRIO_A && a_prio_held == PRIO_B && a_prio_after == PRIO_A &&
                order[0] == 'A' && order[1] == 'B' && order[2] == 'M') ? "PASS" : "FAIL");
    return 0;
}
MSH_CMD_EXPORT(mutex_demo, priority inheritance test);

static volatile unsigned long y_n, y_count[2], y_t0, y_t1;
static volatile int y_finished, y_thr_n = 2;
static void yield_entry(void *p)
{
    int id = (int)(rt_ubase_t)p;
    unsigned long i;
    if (y_t0 == 0) y_t0 = hw_cycles();
    for (i = 0; i < y_n; i++) { y_count[id]++; rt_thread_yield(); }
    y_t1 = hw_cycles();
    if (++y_finished == y_thr_n) rt_sem_release(&tdone);
}
static int yield_bench(int argc, char **argv)
{
    unsigned long n = (argc > 1) ? (unsigned long)atol(argv[1]) : 2000UL;
    int nthr = (argc > 2) ? 1 : 2;      /* a third argument runs one thread alone: the yield finds no peer and does not switch */
    rt_thread_t t1, t2 = RT_NULL;
    y_n = n; y_count[0] = y_count[1] = 0; y_t0 = 0; y_finished = 0; y_thr_n = nthr;
    t1 = rt_thread_create("y1", yield_entry, (void *)0, 256, 4, 5);
    if (nthr > 1) t2 = rt_thread_create("y2", yield_entry, (void *)1, 256, 4, 5);
    if (!t1 || (nthr > 1 && !t2)) { rt_kprintf("yield_bench: out of heap\n"); return 0; }
    rt_enter_critical();                /* both threads ready before either runs; otherwise the first one yields with no peer */
    rt_thread_startup(t1); if (t2) rt_thread_startup(t2);
    rt_exit_critical();
    if (rt_sem_take(&tdone, 20 * RT_TICK_PER_SECOND) != RT_EOK) { rt_kprintf("yield_bench: timeout\n"); return 0; }
    rt_kprintf("yield_bench: threads=%d yields=%lu cycles=%lu cycles_per_%s=%lu\n", nthr, y_count[0] + y_count[1], y_t1 - y_t0, nthr > 1 ? "switch" : "yield", (y_t1 - y_t0) / (y_count[0] + y_count[1]));
    return 0;
}
MSH_CMD_EXPORT(yield_bench, two equal-priority threads yield n times: cycles per switch);

#ifdef FRL_TRACE
/* Switch-path timestamps (build with EXTRA=--define=FRL_TRACE=1). Stamps are written by assembly in context.s (ids 1 to 5) and by
 * frl_trc0 / frl_trc6 (ids 0 and 6) as 16-bit words: id in bits 15..12, low 12 bits of CPU timer 1 (a down counter) in bits 11..0.
 * The host script host/switch_trace.py turns the dump into per-stage cycle counts. */
#define TRC_WORDS 7400
static unsigned int trc_buf[TRC_WORDS];
unsigned long frl_trc_wp = (unsigned long)&trc_buf[0];   /* thread switches before the command also stamp: they land at the start of the buffer */
extern void frl_trc0(void), frl_trc6(void), frl_trc_aa(void);
#if FRL_TRACE >= 2
extern void frl_trc_gg(void);
#endif
unsigned int frl_trc_on;       /* gates the stamps in rt_hw_interrupt_disable / enable (FRL_TRACE=2) */
static void trc_reset(void) { frl_trc_wp = (unsigned long)&trc_buf[0]; }
static unsigned int trc_count(void) { return (unsigned int)((frl_trc_wp - (unsigned long)&trc_buf[0])); }
static void trc_dump(const char *tag)
{
    unsigned int i, n = trc_count();
    rt_kprintf("TRC %s words=%u\n", tag, n);
    for (i = 0; i < n; i++)
    {
        if ((i % 20) == 0) rt_kprintf("T ");
        rt_kprintf("%04x%c", trc_buf[i], ((i % 20) == 19 || i == n - 1) ? '\n' : ' ');
    }
    rt_kprintf("TRC end %s\n", tag);
}
static volatile int y_thr = 2;
static void yield_entry_t(void *p)
{
    int id = (int)(rt_ubase_t)p;
    unsigned long i;
    if (y_t0 == 0) y_t0 = hw_cycles();
    for (i = 0; i < y_n; i++) { y_count[id]++; frl_trc0(); rt_thread_yield(); frl_trc6(); }
    y_t1 = hw_cycles();
    if (++y_finished == y_thr) rt_sem_release(&tdone);
}
/* One phase: nthr threads of equal priority, n yields each; both threads are made ready before either runs. */
static int trace_phase(int nthr, unsigned long n, const char *tag)
{
    rt_thread_t t1, t2 = RT_NULL;
    trc_reset(); frl_trc_on = 1;
    y_n = n; y_count[0] = y_count[1] = 0; y_t0 = 0; y_finished = 0; y_thr = nthr;
    t1 = rt_thread_create("y1", yield_entry_t, (void *)0, 256, 4, 5);
    if (nthr > 1) t2 = rt_thread_create("y2", yield_entry_t, (void *)1, 256, 4, 5);
    if (!t1 || (nthr > 1 && !t2)) { rt_kprintf("switch_trace: out of heap\n"); return -1; }
    rt_enter_critical(); rt_thread_startup(t1); if (t2) rt_thread_startup(t2); rt_exit_critical();
    if (rt_sem_take(&tdone, 20 * RT_TICK_PER_SECOND) != RT_EOK) { rt_kprintf("switch_trace: timeout\n"); return -1; }
    frl_trc_on = 0;
    rt_kprintf("switch_trace %s: threads=%d yields=%lu cycles=%lu cycles_per_yield=%lu\n", tag, nthr, y_count[0] + y_count[1], y_t1 - y_t0, (y_t1 - y_t0) / (y_count[0] + y_count[1]));
    trc_dump(tag);
    return 0;
}
static int switch_trace(int argc, char **argv)
{
    unsigned long n = (argc > 1) ? (unsigned long)atol(argv[1]) : (FRL_TRACE >= 2 ? 330UL : 520UL);
    int i;
    if (n > (FRL_TRACE >= 2 ? 330UL : 520UL)) n = (FRL_TRACE >= 2 ? 330UL : 520UL);
    trc_reset();
    for (i = 0; i < 200; i++) { frl_trc0(); frl_trc6(); }
    trc_dump("cal_cc");
    trc_reset();
    for (i = 0; i < 200; i++) frl_trc_aa();
    trc_dump("cal_aa");
#if FRL_TRACE >= 2
    trc_reset(); frl_trc_on = 1;
    for (i = 0; i < 200; i++) frl_trc_gg();
    frl_trc_on = 0;
    trc_dump("cal_gg");
#endif
    if (trace_phase(1, 2 * n, "nosw") < 0) return 0;     /* a lone thread: yield finds no peer, no switch */
    if (trace_phase(2, n, "main") < 0) return 0;          /* two threads: every yield switches */
    return 0;
}
MSH_CMD_EXPORT(switch_trace, per-stage timestamps of the yield switch (FRL_TRACE build only));
#endif

static struct rt_timer tmr;
static volatile unsigned long tmr_count, tmr_first, tmr_last;
static unsigned long tmr_ms;
static int tmr_on;
static void tmr_cb(void *p) { (void)p; tmr_last = rt_tick_get(); if (tmr_count == 0) tmr_first = tmr_last; tmr_count++; }
static int tmr_start(int argc, char **argv)
{
    tmr_ms = (argc > 1) ? (unsigned long)atol(argv[1]) : 100UL;
    if (tmr_on) { rt_timer_stop(&tmr); rt_timer_detach(&tmr); }
    tmr_count = 0;
    rt_timer_init(&tmr, "swtmr", tmr_cb, RT_NULL, (rt_tick_t)(tmr_ms * RT_TICK_PER_SECOND / 1000UL), RT_TIMER_FLAG_PERIODIC);
    rt_timer_start(&tmr); tmr_on = 1;
    rt_kprintf("tmr_start: period=%lu ms tick=%lu\n", tmr_ms, (unsigned long)rt_tick_get());
    return 0;
}
MSH_CMD_EXPORT(tmr_start, start a periodic timer: tmr_start ms);
static int tmr_stop(int argc, char **argv)
{
    (void)argc; (void)argv;
    rt_timer_stop(&tmr);
    rt_kprintf("tmr_stop: period=%lu ms count=%lu first_tick=%lu last_tick=%lu tick=%lu\n", tmr_ms, tmr_count, tmr_first, tmr_last, (unsigned long)rt_tick_get());
    return 0;
}
MSH_CMD_EXPORT(tmr_stop, stop the timer and print its count);

static int tick_now(int argc, char **argv)
{
    (void)argc; (void)argv;
    rt_kprintf("tick_now: tick=%lu cycles=%lu\n", (unsigned long)rt_tick_get(), hw_cycles());
    return 0;
}
MSH_CMD_EXPORT(tick_now, print kernel tick and CPU cycle counter);

static volatile unsigned long boot_cyc;
static int rtt_info(int argc, char **argv)
{
    rt_size_t total, used, maxused;
    (void)argc; (void)argv;
    rt_memory_info(&total, &used, &maxused);
    rt_kprintf("rtt_info: sysclk=%lu Hz tick_hz=%d heap_words=%lu used=%lu max_used=%lu\n",
               hw_sysclk(), RT_TICK_PER_SECOND, (unsigned long)total, (unsigned long)used, (unsigned long)maxused);
    rt_kprintf("rtt_info2: demo_stack=%d rx_overruns=%u boot_cycles=%lu\n", STK_DEMO, hw_rx_overruns(), boot_cyc);
    return 0;
}
MSH_CMD_EXPORT(rtt_info, heap and clock figures);

int main(void)
{
    boot_cyc = hw_cycles();   /* CPU timer 1 started at the end of hw_init (after the PLL is locked): cycles from there to main() */
    rt_sem_init(&job_a, "job_a", 0, RT_IPC_FLAG_PRIO);
    rt_sem_init(&job_b, "job_b", 0, RT_IPC_FLAG_PRIO);
    rt_sem_init(&pp_a, "pp_a", 0, RT_IPC_FLAG_PRIO);
    rt_sem_init(&pp_b, "pp_b", 0, RT_IPC_FLAG_PRIO);
    rt_sem_init(&done, "done", 0, RT_IPC_FLAG_PRIO);
    rt_sem_init(&tdone, "tdone", 0, RT_IPC_FLAG_PRIO);
    rt_sem_init(&start_b, "start_b", 0, RT_IPC_FLAG_PRIO);
    rt_mutex_init(&mtx, "mtx", RT_IPC_FLAG_PRIO);
    rt_thread_init(&th_a, "demoA", demoA_entry, RT_NULL, stk_a, STK_DEMO, PRIO_A, 5);
    rt_thread_init(&th_b, "demoB", demoB_entry, RT_NULL, stk_b, STK_DEMO, PRIO_B, 5);
    rt_thread_startup(&th_a);
    rt_thread_startup(&th_b);
    return 0;
}
