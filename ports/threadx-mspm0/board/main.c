/* Eclipse ThreadX on the LP-MSPM0L1306: the test image.
 *
 * Four threads and one of each kernel object a small program uses (mutex, queue, semaphore, event flags group):
 *   console  priority 2   reads one-letter commands from UART0 (921,600 baud) and runs the tests below
 *   hi       priority 4   workers: each runs the job the console names, then suspends itself
 *   mid      priority 8
 *   lo       priority 12
 * Commands (a letter, then an optional decimal count, then a line feed; send one byte at a time, 3 ms apart: the UART FIFO holds 4):
 *   V version and configuration   T tick count and timer count   O<n> priority order, n rounds   P<n> mutex with and without
 *   priority inheritance, n rounds each   Q<n> queue: n messages   W benchmarks   M memory   Z reset counters
 * Every answer ends with a line "#DONE <command>".
 * TIMG0 is the cycle counter: 16 bits clocked at the CPU clock (one count = one cycle), SysTick is ThreadX's tick, and
 * I2C1's interrupt line (25), pended by software, is the test interrupt. */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "tx_api.h"

#ifndef STK_CON
#define STK_CON 512
#endif
#ifndef STK_WRK
#define STK_WRK 256
#endif
#ifndef QDEPTH
#define QDEPTH 8
#endif
#ifndef STACK_BYTES
#define STACK_BYTES 256
#endif
#define NPASS 1000
#define NWARM 16

extern uint32_t __STACK_END;

static TX_THREAD t_con, t_hi, t_mid, t_lo;
static ULONG s_con[STK_CON / 4], s_hi[STK_WRK / 4], s_mid[STK_WRK / 4], s_lo[STK_WRK / 4];
static TX_MUTEX mx;
static TX_QUEUE q;
static ULONG qstore[QDEPTH];
static TX_SEMAPHORE bs, bs2;
static TX_EVENT_FLAGS_GROUP ev;

enum { J_NONE, J_ORDER, J_PI, J_QUEUE, J_YIELD, J_SEM, J_IRQ, J_PONG };
#define PONG_RT 40       /* round trips per timed batch: 80 switches, about 30,000 cycles, under the 16-bit wrap */
#define PONG_BATCHES 100
static volatile uint8_t job;
static volatile char logbuf[8];
static volatile uint8_t logn;
static volatile uint32_t lo_prio_seen;
static volatile uint32_t q_n, q_sent, q_recv, q_seqerr, q_full_hits, q_empty_hits;
static volatile uint32_t peer_cnt, hi_cnt, bench_err, bench_stop;
static volatile uint16_t t_hi_stamp, t_isr_stamp;

/* ---- UART0, blocking, no printf ---- */
__attribute__((noinline)) static void pc(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) c); }
__attribute__((noinline)) static void ps(const char *s) { while (*s) pc(*s++); }
__attribute__((noinline)) static void pu(uint32_t v)
{
    char b[11]; int i = 10; b[i] = 0;
    do { b[--i] = (char) ('0' + v % 10); v /= 10; } while (v);
    ps(b + i);
}
__attribute__((noinline)) static void kv(const char *k, uint32_t v) { pc(' '); ps(k); pc('='); pu(v); }

/* ---- cycle counter ---- */
#ifdef SYSTICK_CLOCK   /* second way: ThreadX's own SysTick (down counter, 32,000 per tick) read as an up counter, no TIMG0 */
static inline uint16_t cyc(void) { return (uint16_t) (31999u - SysTick->VAL); }
#define CLK_SPAN 32000u
#else
static inline uint16_t cyc(void) { return (uint16_t) TIMG0->COUNTERREGS.CTR; }
#define CLK_SPAN 65536u
#endif
static inline uint32_t clk_diff(uint16_t t0, uint16_t t1)
{
#ifdef SYSTICK_CLOCK
    return t1 >= t0 ? (uint32_t) (t1 - t0) : (uint32_t) t1 + CLK_SPAN - t0;
#else
    return (uint16_t) (t1 - t0);
#endif
}
static void cyc_init(void)
{
    static const DL_TimerG_ClockConfig clk = {
        .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0};
    static const DL_TimerG_TimerConfig tim = {
        .timerMode = DL_TIMER_TIMER_MODE_PERIODIC_UP, .period = 0xFFFF, .startTimer = DL_TIMER_STOP};
    DL_TimerG_reset(TIMG0);
    DL_TimerG_enablePower(TIMG0);
    delay_cycles(POWER_STARTUP_DELAY);
    DL_TimerG_setClockConfig(TIMG0, (DL_TimerG_ClockConfig *) &clk);
    DL_TimerG_initTimerMode(TIMG0, (DL_TimerG_TimerConfig *) &tim);
    DL_TimerG_enableClock(TIMG0);
    DL_TimerG_startCounter(TIMG0);
}

/* ---- statistics: best, worst, worst with no tick inside, sum ---- */
typedef struct { uint32_t best, worst, wnt, sum; } stat_t;
static stat_t st_yield, st_sem, st_irq_entry, st_irq_thread, st_pong;
static uint32_t timer_read_cost;
static void stat_init(stat_t *s) { s->best = UINT32_MAX; s->worst = 0; s->wnt = 0; s->sum = 0; }
static void stat_add(stat_t *s, uint16_t t0, uint16_t t1, ULONG k0)
{
    uint32_t d = clk_diff(t0, t1);
    if (d < s->best) s->best = d;
    if (d > s->worst) s->worst = d;
    if (tx_time_get() == k0 && d > s->wnt) s->wnt = d;
    s->sum += d;
}

/* test interrupt: I2C1 line, pended by software */
void I2C1_IRQHandler(void)
{
    t_isr_stamp = cyc();
    if (job == J_IRQ) tx_semaphore_put(&bs);
}

/* ---- workers ---- */
#define B_ORDER_HI 1u
#define B_ORDER_MID 2u
#define B_ORDER_LO 4u
#define B_LO_HOLDS 8u
#define B_DONE_A 16u
#define B_DONE_B 32u

static void note(char c, UINT bit) { logbuf[logn++] = c; tx_event_flags_set(&ev, bit, TX_OR); }

static void hi_entry(ULONG x)
{
    (void) x;
    for (;;) {
        switch (job) {
        case J_ORDER: note('H', B_ORDER_HI); break;
        case J_PI:
            tx_mutex_get(&mx, TX_WAIT_FOREVER);
            note('H', B_ORDER_HI);
            tx_mutex_put(&mx);
            break;
        case J_SEM:
        case J_IRQ:
            for (;;) {
                tx_semaphore_get(&bs, TX_WAIT_FOREVER);
                t_hi_stamp = cyc();
                hi_cnt++;
                if (bench_stop) break;
            }
            break;
        case J_PONG:
            for (;;) {
                tx_semaphore_get(&bs, TX_WAIT_FOREVER);
                hi_cnt++;
                tx_semaphore_put(&bs2);
                if (bench_stop) break;
            }
            break;
        default: break;
        }
        tx_thread_suspend(&t_hi);
    }
}

static void mid_entry(ULONG x)
{
    (void) x;
    for (;;) {
        switch (job) {
        case J_ORDER: note('M', B_ORDER_MID); break;
        case J_PI: note('M', B_ORDER_MID); break;
        case J_QUEUE: {                       /* producer: sequence numbers; tries without waiting, then waits */
            ULONG n = q_n, i, m;
            for (i = 0; i < n; i++) {
                m = i;
                if (tx_queue_send(&q, &m, TX_NO_WAIT) == TX_QUEUE_FULL) {
                    q_full_hits++;
                    tx_queue_send(&q, &m, TX_WAIT_FOREVER);
                }
                q_sent++;
                if ((i & 63) == 63) tx_thread_sleep(1);          /* lets the consumer drain the queue now and then */
            }
            tx_event_flags_set(&ev, B_DONE_A, TX_OR);
            break;
        }
        case J_YIELD: {                       /* peer (lo, same priority) must be ready and have run before the clock starts */
            uint32_t i, k;
            stat_init(&st_yield);
            while (peer_cnt == 0) tx_thread_relinquish();
            for (i = 0; i < NWARM + NPASS; i++) {
                ULONG k0 = tx_time_get();
                uint16_t t0, t1;
                k = peer_cnt;
                t0 = cyc();
                tx_thread_relinquish();
                t1 = cyc();
                if (peer_cnt != k + 1) bench_err++;
                if (i >= NWARM) stat_add(&st_yield, t0, t1, k0);
            }
            bench_stop = 1;
            tx_thread_relinquish();
            tx_event_flags_set(&ev, B_DONE_A, TX_OR);
            break;
        }
        case J_SEM:
        case J_IRQ: {                         /* hi is blocked on the semaphore; wake it and read the clock at its first line */
            uint32_t i, k;
            stat_init(&st_sem); stat_init(&st_irq_entry); stat_init(&st_irq_thread);
            for (i = 0; i < NWARM + NPASS; i++) {
                ULONG k0 = tx_time_get();
                uint16_t t0;
                k = hi_cnt;
                t0 = cyc();
                if (job == J_SEM) tx_semaphore_put(&bs);
                else NVIC_SetPendingIRQ(I2C1_INT_IRQn);
                if (hi_cnt != k + 1) bench_err++;
                if (i >= NWARM) {
                    if (job == J_SEM) stat_add(&st_sem, t0, t_hi_stamp, k0);
                    else { stat_add(&st_irq_entry, t0, t_isr_stamp, k0); stat_add(&st_irq_thread, t0, t_hi_stamp, k0); }
                }
            }
            bench_stop = 1;
            tx_semaphore_put(&bs);
            tx_event_flags_set(&ev, B_DONE_A, TX_OR);
            break;
        }
        case J_PONG: {                        /* hi waits on bs; each round trip is two thread switches */
            uint32_t b, j, k;
            stat_init(&st_pong);
            for (b = 0; b < 4 + PONG_BATCHES; b++) {
                ULONG k0 = tx_time_get();
                uint16_t t0, t1;
                k = hi_cnt;
                t0 = cyc();
                for (j = 0; j < PONG_RT; j++) { tx_semaphore_put(&bs); tx_semaphore_get(&bs2, TX_WAIT_FOREVER); }
                t1 = cyc();
                if (hi_cnt != k + PONG_RT) bench_err++;
                if (b >= 4) stat_add(&st_pong, t0, t1, k0);
            }
            bench_stop = 1;
            tx_semaphore_put(&bs);
            tx_event_flags_set(&ev, B_DONE_A, TX_OR);
            break;
        }
        default: break;
        }
        tx_thread_suspend(&t_mid);
    }
}

static void lo_entry(ULONG x)
{
    (void) x;
    for (;;) {
        switch (job) {
        case J_ORDER: note('L', B_ORDER_LO); break;
        case J_PI: {
            ULONG t;
            tx_mutex_get(&mx, TX_WAIT_FOREVER);
            tx_event_flags_set(&ev, B_LO_HOLDS, TX_OR);      /* console wakes at once and starts hi and mid */
            t = tx_time_get();
            while (tx_time_get() - t < 3) {}                /* hold the mutex for 3 to 4 ticks */
            lo_prio_seen = t_lo.tx_thread_priority;   /* tx_thread_info_get returns the priority the thread was created with; this field is the current one */
            note('L', 0);
            tx_mutex_put(&mx);
            tx_event_flags_set(&ev, B_ORDER_LO, TX_OR);
            break;
        }
        case J_QUEUE: {                       /* consumer: checks every number */
            ULONG n = q_n, m, next = 0;
            while (next < n) {
                if (tx_queue_receive(&q, &m, TX_NO_WAIT) == TX_QUEUE_EMPTY) {
                    q_empty_hits++;
                    tx_queue_receive(&q, &m, TX_WAIT_FOREVER);
                }
                if (m != next) q_seqerr++;
                next = m + 1;
                q_recv++;
            }
            tx_event_flags_set(&ev, B_DONE_B, TX_OR);
            break;
        }
        case J_YIELD:
            for (;;) {
                peer_cnt++;
                tx_thread_relinquish();
                if (bench_stop) break;
            }
            break;
        default: break;
        }
        tx_thread_suspend(&t_lo);
    }
}

/* ---- console ---- */
static int getc_wait(void)
{
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) tx_thread_sleep(1);
    return DL_UART_Main_receiveData(UART_0_INST);
}
static ULONG wait_flags(ULONG bits, ULONG ticks)
{
    ULONG got = 0;
    if (tx_event_flags_get(&ev, bits, TX_AND_CLEAR, &got, ticks) != TX_SUCCESS) return 0;
    return got;
}
static void start3(uint8_t j, int lo_first)
{
    job = j; logn = 0;
    if (lo_first) { tx_thread_resume(&t_lo); tx_thread_resume(&t_mid); tx_thread_resume(&t_hi); }
}
static int all_suspended(void)
{
    UINT s1, s2, s3;
    tx_thread_info_get(&t_hi, TX_NULL, &s1, TX_NULL, TX_NULL, TX_NULL, TX_NULL, TX_NULL, TX_NULL);
    tx_thread_info_get(&t_mid, TX_NULL, &s2, TX_NULL, TX_NULL, TX_NULL, TX_NULL, TX_NULL, TX_NULL);
    tx_thread_info_get(&t_lo, TX_NULL, &s3, TX_NULL, TX_NULL, TX_NULL, TX_NULL, TX_NULL, TX_NULL);
    return s1 == TX_SUSPENDED && s2 == TX_SUSPENDED && s3 == TX_SUSPENDED;
}

static void cmd_order(uint32_t n)
{
    uint32_t i, ok = 0, bad = 0, race = 0, timeouts = 0;
    char first_bad[4] = {0, 0, 0, 0};
    for (i = 0; i < n; i++) {
        start3(J_ORDER, 1);                        /* resumed lo, mid, hi: the reverse of their priority */
        if (wait_flags(B_ORDER_HI | B_ORDER_MID | B_ORDER_LO, 50) == 0) { timeouts++; continue; }
        tx_thread_sleep(1);
        if (!all_suspended()) race++;
        if (logn == 3 && logbuf[0] == 'H' && logbuf[1] == 'M' && logbuf[2] == 'L') ok++;
        else { if (!bad) { first_bad[0] = logbuf[0]; first_bad[1] = logbuf[1]; first_bad[2] = logbuf[2]; } bad++; }
    }
    ps("#ORDER"); kv("rounds", n); kv("ok", ok); kv("bad", bad); kv("timeouts", timeouts); kv("not_suspended", race);
    if (bad) { ps(" first_bad="); ps(first_bad); }
    ps("\n");
}

static void pi_round(uint32_t n, UINT opt, const char *want, uint32_t want_prio, const char *name)
{
    uint32_t i, ok = 0, bad = 0, prio_ok = 0, timeouts = 0;
    ULONG inh = 0, inv = 0, d1, d2, d3, d4, d5;
    tx_mutex_create(&mx, "mx", opt);
    for (i = 0; i < n; i++) {
        job = J_PI; logn = 0; lo_prio_seen = 0;
        tx_thread_resume(&t_lo);
        if (wait_flags(B_LO_HOLDS, 20) == 0) { timeouts++; continue; }   /* lo now holds the mutex */
        tx_thread_resume(&t_mid); tx_thread_resume(&t_hi);
        if (wait_flags(B_ORDER_HI | B_ORDER_MID | B_ORDER_LO, 100) == 0) { timeouts++; tx_thread_sleep(20); continue; }
        tx_thread_sleep(1);
        if (logn == 3 && logbuf[0] == want[0] && logbuf[1] == want[1] && logbuf[2] == want[2]) ok++; else bad++;
        if (lo_prio_seen == want_prio) prio_ok++;
    }
#ifdef TX_MUTEX_ENABLE_PERFORMANCE_INFO
    tx_mutex_performance_info_get(&mx, &d1, &d2, &d3, &d4, &inv, &inh);
    (void) d5;
#else
    (void) d1; (void) d2; (void) d3; (void) d4; (void) d5;
#endif
    ps("#PI mode="); ps(name); kv("rounds", n); kv("order_ok", ok); kv("order_bad", bad); kv("lo_prio_ok", prio_ok);
    kv("timeouts", timeouts); kv("kernel_inversions", inv); kv("kernel_inheritances", inh); ps(" want="); ps(want); ps("\n");
    tx_mutex_delete(&mx);
}
static void cmd_pi(uint32_t n)
{
    pi_round(n, TX_INHERIT, "LHM", 4, "inherit");
    pi_round(n, TX_NO_INHERIT, "MLH", 12, "none");
}

static void cmd_queue(uint32_t n)
{
    ULONG s = 0, r = 0, es = 0, fs = 0, fe = 0, to = 0, got;
    q_n = n; q_sent = q_recv = q_seqerr = q_full_hits = q_empty_hits = 0; job = J_QUEUE;
    tx_queue_flush(&q);
#ifdef TX_QUEUE_ENABLE_PERFORMANCE_INFO
    tx_queue_performance_info_get(&q, &s, &r, &es, &fs, &fe, &to);   /* counts before this run */
    ULONG s0 = s, r0 = r, es0 = es, fs0 = fs, fe0 = fe;
#else
    ULONG s0 = 0, r0 = 0, es0 = 0, fs0 = 0, fe0 = 0;
#endif
    tx_thread_resume(&t_lo); tx_thread_resume(&t_mid);
    got = wait_flags(B_DONE_A | B_DONE_B, 200 + n / 2);
    tx_thread_sleep(1);
#ifdef TX_QUEUE_ENABLE_PERFORMANCE_INFO
    tx_queue_performance_info_get(&q, &s, &r, &es, &fs, &fe, &to);
#endif
    ps("#QUEUE"); kv("n", n); kv("finished", got ? 1 : 0); kv("sent", q_sent); kv("received", q_recv); kv("seq_errors", q_seqerr);
    kv("full_hits", q_full_hits); kv("empty_hits", q_empty_hits);
    kv("kernel_sent", s - s0); kv("kernel_received", r - r0); kv("kernel_empty_susp", es - es0); kv("kernel_full_susp", fs - fs0); kv("kernel_full_errors", fe - fe0);
    ps("\n");
}

static void print_stat(const char *name, stat_t *s)
{
    ps("#BENCH "); ps(name); kv("best", s->best); kv("worst", s->worst); kv("worst_no_tick", s->wnt);
    kv("sum", s->sum); kv("n", s == &st_pong ? PONG_BATCHES : NPASS); kv("err", bench_err); ps("\n");
}
static void cmd_bench(void)
{
    UINT old;
    /* cost of one timer read, best of 16 back-to-back pairs */
    uint32_t i, best = 99;
    for (i = 0; i < 16; i++) { uint16_t a = cyc(), b = cyc(); if ((uint16_t) (b - a) < best) best = (uint16_t) (b - a); }
    timer_read_cost = best;
    /* 1: yield between two equal-priority threads that are both ready */
    bench_err = 0; bench_stop = 0; peer_cnt = 0; job = J_YIELD;
    tx_thread_priority_change(&t_lo, 8, &old);
    tx_thread_resume(&t_lo); tx_thread_resume(&t_mid);
    if (!wait_flags(B_DONE_A, 2000)) ps("#BENCH yield timeout\n");
    tx_thread_sleep(2);
    tx_thread_priority_change(&t_lo, 12, &old);
    print_stat("yield_round_trip", &st_yield);
    /* 2 and 3: wake the higher-priority thread from a thread (semaphore put) and from the interrupt */
    for (i = 0; i < 2; i++) {
        bench_err = 0; bench_stop = 0; hi_cnt = 0; job = i ? J_IRQ : J_SEM;
        tx_semaphore_delete(&bs); tx_semaphore_create(&bs, "bs", 0);
        tx_thread_resume(&t_hi); tx_thread_sleep(3);              /* hi runs and blocks on the semaphore */
        tx_thread_resume(&t_mid);
        if (!wait_flags(B_DONE_A, 2000)) ps("#BENCH wake timeout\n");
        tx_thread_sleep(2);
        if (i) { print_stat("irq_entry", &st_irq_entry); print_stat("irq_to_thread", &st_irq_thread); }
        else print_stat("sem_put_to_thread", &st_sem);
    }
    /* 4: two threads hand a semaphore back and forth (the AM243 port's pattern); n is batches of PONG_RT round trips */
    bench_err = 0; bench_stop = 0; hi_cnt = 0; job = J_PONG;
    tx_semaphore_delete(&bs); tx_semaphore_create(&bs, "bs", 0);
    tx_semaphore_delete(&bs2); tx_semaphore_create(&bs2, "bs2", 0);
    tx_thread_resume(&t_hi); tx_thread_sleep(3);
    tx_thread_resume(&t_mid);
    if (!wait_flags(B_DONE_A, 2000)) ps("#BENCH pong timeout\n");
    tx_thread_sleep(2);
    print_stat("pong_batch", &st_pong); ps("#BENCH pong"); kv("round_trips_per_batch", PONG_RT); kv("batches", PONG_BATCHES); ps("\n");
    job = J_NONE;
    ps("#BENCH clock "); ps(CLK_SPAN == 65536u ? "TIMG0" : "SysTick"); ps("\n");
    ps("#BENCH timer_read"); kv("cycles", timer_read_cost); ps("\n");
}

static uint32_t stack_used(const void *base, uint32_t size)
{
    const uint8_t *p = (const uint8_t *) base, *e = p + size;
    while (p < e && *p == 0xEF) p++;
    return (uint32_t) (e - p);
}
static void cmd_mem(void)
{
    const uint8_t *lo = (const uint8_t *) ((uintptr_t) &__STACK_END - STACK_BYTES), *p = lo;
    while (p < (const uint8_t *) &__STACK_END && *p == 0xA5) p++;
    ps("#MEM stack_used_console"); kv("used", stack_used(s_con, sizeof s_con)); kv("size", sizeof s_con);
    ps("\n#MEM stack_used_hi"); kv("used", stack_used(s_hi, sizeof s_hi)); kv("size", sizeof s_hi);
    ps("\n#MEM stack_used_mid"); kv("used", stack_used(s_mid, sizeof s_mid)); kv("size", sizeof s_mid);
    ps("\n#MEM stack_used_lo"); kv("used", stack_used(s_lo, sizeof s_lo)); kv("size", sizeof s_lo);
    ps("\n#MEM stack_interrupt"); kv("used", (uint32_t) ((const uint8_t *) &__STACK_END - p)); kv("size", STACK_BYTES);
    ps("\n#MEM sizeof"); kv("thread", sizeof(TX_THREAD)); kv("mutex", sizeof(TX_MUTEX)); kv("queue", sizeof(TX_QUEUE));
    kv("semaphore", sizeof(TX_SEMAPHORE)); kv("event_flags", sizeof(TX_EVENT_FLAGS_GROUP)); ps("\n");
}

static void console_entry(ULONG x)
{
    char cmd; uint32_t n;
    (void) x;
    tx_thread_sleep(5);                           /* let the workers be created and parked */
    ps("#READY ThreadX "); pu(THREADX_MAJOR_VERSION); pc('.'); pu(THREADX_MINOR_VERSION); pc('.'); pu(THREADX_PATCH_VERSION);
    kv("tick_hz", TX_TIMER_TICKS_PER_SECOND); ps("\n");
    for (;;) {
        int c = getc_wait();
        if (c < 'A' || c > 'Z') continue;
        cmd = (char) c; n = 0;
        while ((c = getc_wait()) != '\n') if (c >= '0' && c <= '9') n = n * 10 + (uint32_t) (c - '0');
        switch (cmd) {
        case 'V': ps("#VERSION ThreadX "); pu(THREADX_MAJOR_VERSION); pc('.'); pu(THREADX_MINOR_VERSION); pc('.'); pu(THREADX_PATCH_VERSION);
            kv("tick_hz", TX_TIMER_TICKS_PER_SECOND); kv("max_prio", TX_MAX_PRIORITIES); kv("queue_words", QDEPTH); ps("\n"); break;
        case 'T': ps("#TICKS"); kv("ms", tx_time_get()); kv("cyc", cyc()); ps("\n"); break;
        case 'O': cmd_order(n ? n : 100); break;
        case 'P': cmd_pi(n ? n : 20); break;
        case 'Q': cmd_queue(n ? n : 1000); break;
        case 'W': cmd_bench(); break;
        case 'M': cmd_mem(); break;
        default: ps("#ERR unknown command\n"); break;
        }
        ps("#DONE "); pc(cmd); pc('\n');
    }
}

void tx_application_define(void *first_unused_memory)
{
    (void) first_unused_memory;
    tx_thread_create(&t_con, "con", console_entry, 0, s_con, sizeof s_con, 2, 2, TX_NO_TIME_SLICE, TX_AUTO_START);
    tx_thread_create(&t_hi, "hi", hi_entry, 0, s_hi, sizeof s_hi, 4, 4, TX_NO_TIME_SLICE, TX_DONT_START);
    tx_thread_create(&t_mid, "mid", mid_entry, 0, s_mid, sizeof s_mid, 8, 8, TX_NO_TIME_SLICE, TX_DONT_START);
    tx_thread_create(&t_lo, "lo", lo_entry, 0, s_lo, sizeof s_lo, 12, 12, TX_NO_TIME_SLICE, TX_DONT_START);
    tx_queue_create(&q, "q", 1, qstore, sizeof qstore);
    tx_semaphore_create(&bs, "bs", 0);
    tx_semaphore_create(&bs2, "bs2", 0);
    tx_event_flags_create(&ev, "ev");
}

int main(void)
{
    { uint8_t *lo = (uint8_t *) ((uintptr_t) &__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *) __get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    SYSCFG_DL_init();
    cyc_init();
    NVIC_SetPriority(I2C1_INT_IRQn, 1);
    NVIC_EnableIRQ(I2C1_INT_IRQn);
    tx_kernel_enter();
    for (;;) {}
}
