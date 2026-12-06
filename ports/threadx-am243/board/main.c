/* Fox Red Labs: Eclipse ThreadX on one Cortex-R5F core of the LP-AM243 (core 0, RAM only, TI Arm Clang, MCU+ SDK in no-RTOS mode).
 *
 * What is here: board start-up (SDK System_init/Board_init), the ThreadX tick from TIMER9, a latency timer on TIMER10,
 * a console thread that answers one-line commands on UART0, and the test threads (priority inheritance, time slicing,
 * context switch, latency, timer callback). Upstream's sample_threadx.c is compiled unchanged (main and
 * tx_application_define renamed on the command line) and its eight threads and counters are what the host script reads.
 * Build: ports/threadx-am243/build.sh. Console: 115200 8N1.
 *
 * Interrupts: the SDK's VIM driver (HwiP_construct / HwiP_irq_handler_c) dispatches; frl_vectors.S puts ThreadX's context
 * save and restore around that dispatcher. All code that ThreadX or an interrupt can run is ARM state (-marm) because
 * the Cortex-R5 port builds new thread frames in ARM state. No code on a thread or interrupt path uses the VFP. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include <kernel/dpl/HwiP.h>
#include <kernel/nortos/dpl/r5/HwiP_armv7r_vim.h>
#include <kernel/dpl/TimerP.h>
#include <drivers/soc.h>
#include <drivers/sciclient.h>
#include "tx_api.h"

/* ---- hardware ---- */
#define UART0        0x02800000u
#define U_RHR        (*(volatile uint32_t *)(UART0 + 0x00))
#define U_LSR        (*(volatile uint32_t *)(UART0 + 0x14))
#define TIMER9_BASE  0x02490000u
#define TIMER10_BASE 0x024A0000u
#define TIMER9_INT   161u            /* CSLR_R5FSS0_CORE0_INTR_TIMER9_INTR_PEND_0 */
#define TIMER10_INT  162u            /* CSLR_R5FSS0_CORE0_INTR_TIMER10_INTR_PEND_0 */
#define TIMER9_CLKSEL  0x430081D4u   /* CTRLMMR TIMER9_CLKSEL: 0 = HFOSC0 (25 MHz), like TIMER8 in the SDK's ClockP */
#define TIMER10_CLKSEL 0x430081D8u
/* TIMER8 to TIMER11 on this part are K3 DMTimers (the SDK's TimerP.c drives them): up-counter TCRR from TLDR to 0xFFFFFFFF, then reload and interrupt */
#define T_TCLR(b)    (*(volatile uint32_t *)((b) + 0x38u))
#define T_TCRR(b)    (*(volatile uint32_t *)((b) + 0x3Cu))
#define T_TLDR(b)    (*(volatile uint32_t *)((b) + 0x40u))
#define T_RAW(b)     (*(volatile uint32_t *)((b) + 0x24u))
#define TIMER_HZ     25000000u
#define CYC_PER_TCLK 32u             /* 800 MHz core clock / 25 MHz timer clock */
#define LAT_PERIOD_NS 1001240u       /* 25,031 timer clocks: walks past the 1 ms tick so the two never stay in step */
#define LAT_EVENTS   10000u

static inline uint32_t pmu(void) { uint32_t v; __asm__ volatile("mrc p15, 0, %0, c9, c13, 0" : "=r"(v)); return v; }
static void pmu_init(void) {
  uint32_t v;
  __asm__ volatile("mrc p15, 0, %0, c9, c12, 0" : "=r"(v));
  v |= 5u; v &= ~8u;                                   /* E = 1, reset cycle counter, D = 0 (count every cycle) */
  __asm__ volatile("mcr p15, 0, %0, c9, c12, 0" :: "r"(v));
  v = 0x80000000u;
  __asm__ volatile("mcr p15, 0, %0, c9, c12, 1" :: "r"(v)); /* PMCNTENSET: cycle counter on */
}

/* ---- console output (polled, from the console thread and from start-up) ---- */
static void uart_put(char c) { while (!(U_LSR & 0x20u)) { } U_RHR = (uint32_t)(unsigned char)c; }
static void say(const char *s) { for (; *s; s++) { if (*s == '\n') uart_put('\r'); uart_put(*s); } }
static int uart_get(void) { return (U_LSR & 1u) ? (int)(U_RHR & 0xffu) : -1; }
static char obuf[320];
#define SAY(...) do { snprintf(obuf, sizeof obuf, __VA_ARGS__); say(obuf); } while (0)

/* ---- upstream sample (compiled unchanged; main and tx_application_define renamed by -D) ---- */
extern ULONG thread_0_counter, thread_1_counter, thread_1_messages_sent, thread_2_counter, thread_2_messages_received;
extern ULONG thread_3_counter, thread_4_counter, thread_5_counter, thread_6_counter, thread_7_counter;
extern void sample_application_define(void *first_unused_memory);
extern TX_THREAD thread_0, thread_1, thread_2, thread_3, thread_4, thread_5, thread_6, thread_7;
extern void _tx_timer_interrupt(void);
extern TX_THREAD *_tx_thread_created_ptr;
extern ULONG _tx_thread_created_count;
extern uint8_t __IRQ_STACK_START[], __IRQ_STACK_END[];

uint8_t frl_tx_free_memory[16384] __attribute__((aligned(8)));   /* ThreadX's "first unused memory": the sample's byte pool */

/* ---- tick and latency timers ---- */
static HwiP_Object tick_hwi, lat_hwi;
static volatile ULONG lat_run;             /* 1 while collecting */
static volatile ULONG lat_posted, lat_taken, lat_over;
static uint32_t lat_isr_pmu[LAT_EVENTS], lat_isr_uc[LAT_EVENTS];
static uint32_t lat_to_isr[LAT_EVENTS], lat_isr_thr[LAT_EVENTS], lat_total[LAT_EVENTS];
static TX_SEMAPHORE lat_sem;
static volatile ULONG tick_isr_count;

static void tick_isr(void *a) {
  (void)a;
  TimerP_clearOverflowInt(TIMER9_BASE);
  tick_isr_count++;
  _tx_timer_interrupt();                   /* ThreadX's own tick processing (tx_timer_interrupt.S, unchanged) */
}

/* ---- queue invariant sampler (command QS): the upstream sample's counters and its queue, read from an interrupt.
   An IRQ handler runs with interrupts off and ThreadX services keep them off while they change a queue, so every sample is one
   consistent snapshot taken at a random instruction of the two sample threads (the timer period is not a multiple of the tick).
   Message contents are the value of thread_1_messages_sent when the message was enqueued, so in a non-empty queue the front message
   is the number of messages received (R) and the last one plus one is the number sent (S):
     e1 = S - thread_1_messages_sent and e2 = R - thread_2_messages_received must each be 0 or 1 (a service has returned but the
     sample's own increment has not run yet), and S - R must equal the queue's enqueued count.
   An empty queue has S = R, so only thread_1_messages_sent - thread_2_messages_received in -1..1 can be checked. */
extern TX_QUEUE queue_0;
#define QS_SAMPLES   1000000u
#define QS_PERIOD_NS 49720u          /* 1,243 timer clocks of 40 ns: 20.1 kHz, 20.11 samples per tick, drifts against the 1 ms tick and the 4 ms slice */
static volatile ULONG qs_mode, qs_n, qs_bad, qs_badcount;
static ULONG qs_hist_raw[110];        /* m1 - m2 + 3, index 0..109; values outside -3..106 go to qs_raw_out */
static ULONG qs_raw_out, qs_hist_q[101], qs_e[4], qs_d[3], qs_first_bad[8];
static LONG qs_min_raw = 0x7fffffff, qs_max_raw = -0x7fffffff;
static void qs_sample(void) {
  ULONG m1 = thread_1_messages_sent, m2 = thread_2_messages_received, q = queue_0.tx_queue_enqueued;
  LONG raw = (LONG)(m1 - m2);
  int bad = 0;
  if (raw < qs_min_raw) qs_min_raw = raw;
  if (raw > qs_max_raw) qs_max_raw = raw;
  if (raw >= -3 && raw <= 106) qs_hist_raw[raw + 3]++; else qs_raw_out++;
  if (q <= 100) qs_hist_q[q]++; else bad = 1;
  ULONG front = 0, last = 0;
  if (q > 0 && q <= 100) {
    ULONG *w = queue_0.tx_queue_write;
    front = *queue_0.tx_queue_read;
    last = (w == queue_0.tx_queue_start) ? *(queue_0.tx_queue_end - 1) : *(w - 1);
    ULONG e1 = last + 1 - m1, e2 = front - m2;
    if (last + 1 - front != q) { bad = 1; qs_badcount++; }
    if (e1 > 1 || e2 > 1) bad = 1; else qs_e[e1 * 2 + e2]++;
  } else if (q == 0) {
    LONG d = raw;
    if (d < -1 || d > 1) bad = 1; else qs_d[d + 1]++;
  }
  if (bad) {
    if (qs_bad == 0) { qs_first_bad[0] = m1; qs_first_bad[1] = m2; qs_first_bad[2] = q; qs_first_bad[3] = front; qs_first_bad[4] = last; }
    qs_bad++;
  }
  qs_n++;
}

static void lat_isr(void *a) {
  (void)a;
  if (qs_mode) {
    TimerP_clearOverflowInt(TIMER10_BASE);
    if (qs_n < QS_SAMPLES) qs_sample();
    if (qs_n >= QS_SAMPLES) { TimerP_stop(TIMER10_BASE); qs_mode = 0; }
    return;
  }
  uint32_t t = pmu();
  uint32_t uc = T_TCRR(TIMER10_BASE) - T_TLDR(TIMER10_BASE);   /* timer clocks since the overflow that raised this interrupt */
  TimerP_clearOverflowInt(TIMER10_BASE);
  if (lat_run) {
    if (lat_posted < LAT_EVENTS) {
      lat_isr_pmu[lat_posted] = t; lat_isr_uc[lat_posted] = uc; lat_posted++;
      tx_semaphore_put(&lat_sem);
    }
    if (lat_posted >= LAT_EVENTS) { TimerP_stop(TIMER10_BASE); lat_run = 0; }
  }
}

static void hw_timers_init(void) {
  SOC_moduleClockEnable(TISCI_DEV_TIMER9, 1);
  SOC_moduleClockEnable(TISCI_DEV_TIMER10, 1);
  SOC_controlModuleUnlockMMR(SOC_DOMAIN_ID_MAIN, 2);
  *(volatile uint32_t *)TIMER9_CLKSEL = 0u;
  *(volatile uint32_t *)TIMER10_CLKSEL = 0u;
  SOC_controlModuleLockMMR(SOC_DOMAIN_ID_MAIN, 2);

  TimerP_Params tp;
  TimerP_Params_init(&tp);
  tp.inputPreScaler = 1; tp.inputClkHz = TIMER_HZ; tp.enableOverflowInt = 1;
  tp.periodInUsec = 1000000u / TX_TIMER_TICKS_PER_SECOND; tp.periodInNsec = 0;
  TimerP_setup(TIMER9_BASE, &tp);
  tp.periodInUsec = 0; tp.periodInNsec = LAT_PERIOD_NS;
  TimerP_setup(TIMER10_BASE, &tp);

  HwiP_Params hp;
  HwiP_Params_init(&hp);
  hp.intNum = TIMER9_INT; hp.callback = tick_isr; hp.priority = 4; hp.isPulse = 0;
  HwiP_construct(&tick_hwi, &hp);
  HwiP_Params_init(&hp);
  hp.intNum = TIMER10_INT; hp.callback = lat_isr; hp.priority = 2; hp.isPulse = 0;
  HwiP_construct(&lat_hwi, &hp);
}

/* The SDK enables the VIM's vector port (HWIP_VIM_VIC_ENABLE): the core takes the handler address for each interrupt from
   the VIM's per-interrupt vector register, not from the vector table, and HwiP_construct fills every register with the SDK's own
   HwiP_irq_handler (which knows nothing about ThreadX). Point every interrupt at ThreadX's entry instead. */
extern void frl_tx_irq_entry(void);
#define VIM_BASE 0x2FFF0000u
#define VIM_INT_VEC(i) (*(volatile uint32_t *)(VIM_BASE + 0x2000u + 4u * (i)))
static void vim_use_threadx_entry(void) {
  for (uint32_t i = 0; i < 512; i++) VIM_INT_VEC(i) = (uint32_t)(uintptr_t)frl_tx_irq_entry;
}

/* IRQ dispatcher, called by frl_vectors.S between ThreadX's context save and restore. The same steps as the SDK's
   HwiP_irq_handler_c (read the active interrupt from the VIM, raise the software priority, call the registered callback, clear
   and acknowledge) without its HwiP_enable() around the callback: the library build opens interrupts there, which is safe only
   behind the SDK's own assembly entry (it switches to supervisor mode first). ThreadX's entry stays in IRQ mode with
   interrupts off, so interrupts do not nest. */
void frl_irq_dispatch_c(void) {
  uint32_t intNum, priority;
  if (HwiP_getIRQ(&intNum, &priority) == SystemP_SUCCESS) {
    uint32_t oldPriority = HwiP_updateActivePrioritySW(priority);
    uint32_t isPulse = HwiP_isPulse(intNum);
    HwiP_FxnCallback isr = gHwiCtrl.isr[intNum];
    void *args = gHwiCtrl.isrArgs[intNum];
    if (isPulse != 0U) HwiP_clearInt(intNum);
    if (isr != NULL) isr(args);
    if (isPulse == 0U) HwiP_clearInt(intNum);
    HwiP_ackIRQ(intNum);
    HwiP_restoreActivePrioritySW(oldPriority);
  } else {
    gHwiCtrl.spuriousIRQCount++;
    HwiP_ackIRQ(0);
  }
}

/* called from _tx_initialize_low_level */
void frl_tick_start(void) { TimerP_start(TIMER9_BASE); }

/* ---- test threads ---- */
#define STK_WORDS 1024
#define PRIO_LAT 2
#define PRIO_CSW 3
#define PRIO_PI_H 5
#define PRIO_PI_M 6
#define PRIO_PI_L 7
#define PRIO_SLICE 9
#define PRIO_CONSOLE 15

static TX_THREAD th_console, th_lat, th_csw_a, th_csw_b, th_pi_l, th_pi_m, th_pi_h, th_sl_a, th_sl_b;
static ULONG stk_console[4096 / 4] __attribute__((aligned(8)));
static ULONG stk_lat[STK_WORDS] __attribute__((aligned(8))), stk_csw_a[STK_WORDS] __attribute__((aligned(8))), stk_csw_b[STK_WORDS] __attribute__((aligned(8)));
static ULONG stk_pi_l[STK_WORDS] __attribute__((aligned(8))), stk_pi_m[STK_WORDS] __attribute__((aligned(8))), stk_pi_h[STK_WORDS] __attribute__((aligned(8)));
static ULONG stk_sl_a[STK_WORDS] __attribute__((aligned(8))), stk_sl_b[STK_WORDS] __attribute__((aligned(8)));

/* latency thread: wakes on the semaphore the timer interrupt posts and stamps the cycle counter */
static void lat_entry(ULONG in) {
  (void)in;
  for (;;) {
    tx_semaphore_get(&lat_sem, TX_WAIT_FOREVER);
    uint32_t t2 = pmu();
    ULONG i = lat_taken;
    if (i < LAT_EVENTS && i < lat_posted) {
      uint32_t to_isr = lat_isr_uc[i] * CYC_PER_TCLK;           /* timer clocks since the compare event, times 32 core cycles */
      uint32_t isr_thr = t2 - lat_isr_pmu[i];
      lat_to_isr[i] = to_isr; lat_isr_thr[i] = isr_thr; lat_total[i] = to_isr + isr_thr;
      lat_taken = i + 1;
    }
  }
}

/* context switch: two equal-priority threads yielding to each other */
static TX_SEMAPHORE csw_go, csw_go_b, csw_done;
static volatile ULONG csw_stop;
#define CSW_BATCHES 100
#define CSW_PER_BATCH 1000
static uint32_t csw_cycles[CSW_BATCHES];
static void csw_a_entry(ULONG in) {
  (void)in;
  for (;;) {
    tx_semaphore_get(&csw_go, TX_WAIT_FOREVER);
    csw_stop = 0;
    tx_semaphore_put(&csw_go_b);                                /* B becomes ready (same priority: it waits for our first yield) */
    for (int b = 0; b < CSW_BATCHES; b++) {
      uint32_t t0 = pmu();
      for (int i = 0; i < CSW_PER_BATCH; i++) tx_thread_relinquish();
      csw_cycles[b] = pmu() - t0;
    }
    csw_stop = 1;
    tx_thread_relinquish();                                      /* let B see the flag and go back to waiting */
    tx_semaphore_put(&csw_done);
  }
}
static void csw_b_entry(ULONG in) {
  (void)in;
  for (;;) {
    tx_semaphore_get(&csw_go_b, TX_WAIT_FOREVER);
    while (!csw_stop) tx_thread_relinquish();
  }
}

/* the same two-switch round trip the SDK's FreeRTOS task_switch example times: ping gives a semaphore to a higher-priority pong, which gives one
   back and blocks; each iteration is two task switches with a semaphore give and take on each side */
static TX_THREAD th_pp_ping, th_pp_pong;
static ULONG stk_pp_ping[STK_WORDS] __attribute__((aligned(8))), stk_pp_pong[STK_WORDS] __attribute__((aligned(8)));
static TX_SEMAPHORE pp_go, pp_ping_sem, pp_pong_sem, pp_done;
static uint32_t pp_cycles[CSW_BATCHES];
static void pp_ping_entry(ULONG in) {
  (void)in;
  for (;;) {
    tx_semaphore_get(&pp_go, TX_WAIT_FOREVER);
    for (int b = 0; b < CSW_BATCHES; b++) {
      uint32_t t0 = pmu();
      for (int i = 0; i < CSW_PER_BATCH; i++) { tx_semaphore_put(&pp_pong_sem); tx_semaphore_get(&pp_ping_sem, TX_WAIT_FOREVER); }
      pp_cycles[b] = pmu() - t0;
    }
    tx_semaphore_put(&pp_done);
  }
}
static void pp_pong_entry(ULONG in) {
  (void)in;
  for (;;) { tx_semaphore_get(&pp_pong_sem, TX_WAIT_FOREVER); tx_semaphore_put(&pp_ping_sem); }
}

/* priority inheritance: L holds a mutex, H (higher) waits for it, M (between) is busy. With inheritance L runs at H's
   priority while H waits, so M cannot run before H gets the mutex. */
static TX_MUTEX pi_mtx_inh, pi_mtx_no;
static TX_MUTEX *pi_m;
static TX_SEMAPHORE pi_go_l, pi_go_h, pi_go_m, pi_done;
static volatile ULONG pi_m_count, pi_h_acq_m, pi_h_acq_tick, pi_start_tick, pi_l_prio_min, pi_h_ok;
static void pi_l_entry(ULONG in) {
  (void)in;
  for (;;) {
    tx_semaphore_get(&pi_go_l, TX_WAIT_FOREVER);
    pi_l_prio_min = PRIO_PI_L;
    tx_mutex_get(pi_m, TX_WAIT_FOREVER);
    tx_semaphore_put(&pi_go_h);                                  /* H preempts here, resumes M and blocks on the mutex */
    ULONG end = tx_time_get() + 20;
    while (tx_time_get() < end) {                                /* 20 ticks of work inside the critical section */
      UINT pr = th_pi_l.tx_thread_priority;                      /* the current priority; tx_thread_info_get returns the original one */
      if (pr < pi_l_prio_min) pi_l_prio_min = pr;
    }
    tx_mutex_put(pi_m);
  }
}
static void pi_h_entry(ULONG in) {
  (void)in;
  for (;;) {
    tx_semaphore_get(&pi_go_h, TX_WAIT_FOREVER);
    pi_start_tick = tx_time_get();
    tx_semaphore_put(&pi_go_m);                                  /* M is ready but lower than H */
    UINT s = tx_mutex_get(pi_m, 500);
    pi_h_acq_m = pi_m_count; pi_h_acq_tick = tx_time_get() - pi_start_tick; pi_h_ok = (s == TX_SUCCESS);
    if (s == TX_SUCCESS) tx_mutex_put(pi_m);
    tx_semaphore_put(&pi_done);
  }
}
static void pi_m_entry(ULONG in) {
  (void)in;
  for (;;) {
    tx_semaphore_get(&pi_go_m, TX_WAIT_FOREVER);
    ULONG end = tx_time_get() + 40;
    while (tx_time_get() < end) pi_m_count++;
  }
}

/* time slicing: two equal-priority busy threads with a 10-tick slice */
#define SLICE_TICKS 10
#define SLICE_RUN_TICKS 2000
#define MAXJ 256
static TX_SEMAPHORE sl_go, sl_done;
static ULONG sl_end;
static volatile ULONG sl_count[2], sl_ticks[2], sl_nj[2];
static ULONG sl_jump[2][MAXJ];
static void sl_body(int w) {
  ULONG last = tx_time_get();
  for (;;) {
    sl_count[w]++;
    ULONG t = tx_time_get();
    if (t != last) {
      if (t - last > 1 && sl_nj[w] < MAXJ) sl_jump[w][sl_nj[w]++] = t - last;
      sl_ticks[w]++; last = t;
      if (t >= sl_end) break;
    }
  }
}
/* A starts first (it preempts the console), then releases B, which is ready at the same priority: the time slice is what lets B run */
static void sl_a_entry(ULONG in) { (void)in; for (;;) { tx_semaphore_get(&sl_go, TX_WAIT_FOREVER); tx_semaphore_put(&sl_go); sl_body(0); tx_semaphore_put(&sl_done); } }
static void sl_b_entry(ULONG in) { (void)in; for (;;) { tx_semaphore_get(&sl_go, TX_WAIT_FOREVER); sl_body(1); tx_semaphore_put(&sl_done); } }

/* periodic timer callback (runs in ThreadX's timer thread) */
static TX_TIMER cb_timer;
static volatile ULONG cb_n;
static volatile uint32_t cb_last, cb_min = 0xFFFFFFFFu, cb_max;
static volatile uint64_t cb_sum;
#define CB_PERIOD_TICKS 100
static void cb_fn(ULONG in) {
  (void)in;
  uint32_t now = pmu();
  if (cb_n > 0) {
    uint32_t d = now - cb_last;
    cb_sum += d; if (d < cb_min) cb_min = d; if (d > cb_max) cb_max = d;
  }
  cb_last = now; cb_n++;
}

/* ---- console ---- */
static void sort_u32(uint32_t *a, uint32_t n) {
  for (uint32_t gap = n / 2; gap > 0; gap /= 2)
    for (uint32_t i = gap; i < n; i++) { uint32_t v = a[i], j = i; while (j >= gap && a[j - gap] > v) { a[j] = a[j - gap]; j -= gap; } a[j] = v; }
}
static uint32_t scratch[LAT_EVENTS];
static void lat_report(const char *nm, uint32_t *src, uint32_t n) {
  memcpy(scratch, src, n * sizeof(uint32_t));
  sort_u32(scratch, n);
  SAY("LATR %s n=%lu min=%lu median=%lu p99=%lu max=%lu\n", nm, (unsigned long)n, (unsigned long)scratch[0],
      (unsigned long)scratch[n / 2], (unsigned long)scratch[(uint32_t)((uint64_t)n * 99 / 100)], (unsigned long)scratch[n - 1]);
}

static void cmd_stat(void) {
  TX_INTERRUPT_SAVE_AREA
  ULONG c[16], ql; uint32_t p;
  TX_DISABLE
  c[0] = tx_time_get(); p = pmu();
  c[1] = thread_0_counter; c[2] = thread_1_counter; c[3] = thread_1_messages_sent; c[4] = thread_2_counter; c[5] = thread_2_messages_received;
  c[6] = thread_3_counter; c[7] = thread_4_counter; c[8] = thread_5_counter; c[9] = thread_6_counter; c[10] = thread_7_counter;
  c[11] = cb_n; c[12] = lat_taken; c[13] = tick_isr_count;
  c[14] = queue_0.tx_queue_enqueued;
  if (c[14] > 0 && c[14] <= 100) {                       /* front and last message, in the same interrupt-off section */
    ULONG *w = queue_0.tx_queue_write;
    c[15] = *queue_0.tx_queue_read;
    ql = (w == queue_0.tx_queue_start) ? *(queue_0.tx_queue_end - 1) : *(w - 1);
  } else { c[15] = 0; ql = 0; }
  TX_RESTORE
  SAY("STAT ticks=%lu pmu=%lu c0=%lu c1=%lu m1=%lu c2=%lu m2=%lu c3=%lu c4=%lu c5=%lu c6=%lu c7=%lu cb=%lu lat=%lu isr=%lu q=%lu qf=%lu ql=%lu\n",
      c[0], (unsigned long)p, c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[10], c[11], c[12], c[13], c[14], c[15], ql);
}

static void stk_one(TX_THREAD *t) {
  UINT pr; CHAR *nm;
  tx_thread_info_get(t, &nm, TX_NULL, TX_NULL, &pr, TX_NULL, TX_NULL, TX_NULL, TX_NULL);
  ULONG start = (ULONG)t->tx_thread_stack_start, size = t->tx_thread_stack_size, end = (ULONG)t->tx_thread_stack_end + 1;
  ULONG high = (ULONG)t->tx_thread_stack_highest_ptr;
  ULONG used_chk = end - high;                          /* ThreadX's own tracker (updated when the thread suspends) */
  ULONG *w = (ULONG *)start; ULONG k = 0;               /* ThreadX fills new stacks with 0xEFEFEFEF; first changed word from the bottom */
  while (k < size / 4 && w[k] == 0xEFEFEFEFu) k++;
  ULONG used_scan = size - k * 4;
  SAY("STK %s prio=%u size=%lu used_checker=%lu used_scan=%lu\n", nm, pr, size, used_chk, used_scan);
}
static void cmd_stk(void) {
  TX_THREAD *t = _tx_thread_created_ptr;
  for (ULONG i = 0; i < _tx_thread_created_count && t; i++, t = t->tx_thread_created_next) stk_one(t);
  uint8_t *p = __IRQ_STACK_START; while (p < __IRQ_STACK_END && *p == 0xA5) p++;
  SAY("STK IRQ_stack size=%lu used_scan=%lu\n", (unsigned long)(__IRQ_STACK_END - __IRQ_STACK_START), (unsigned long)(__IRQ_STACK_END - p));
  SAY("STK END\n");
}

static void cmd_pi(int inherit) {
  pi_m = inherit ? &pi_mtx_inh : &pi_mtx_no;
  pi_m_count = 0; pi_h_acq_m = 0xFFFFFFFFu; pi_h_ok = 0;
  tx_semaphore_put(&pi_go_l);
  UINT s = tx_semaphore_get(&pi_done, 1000);
  tx_thread_sleep(60);                                          /* let M finish its 40 ticks */
  SAY("PI inherit=%d done=%d h_ok=%lu l_prio_min=%lu m_count_at_h_acquire=%lu h_wait_ticks=%lu m_count_total=%lu\n",
      inherit, s == TX_SUCCESS, pi_h_ok, pi_l_prio_min, pi_h_acq_m, pi_h_acq_tick, pi_m_count);
}

static void cmd_slice(void) {
  memset((void *)sl_count, 0, sizeof sl_count); memset((void *)sl_ticks, 0, sizeof sl_ticks); memset((void *)sl_nj, 0, sizeof sl_nj);
  sl_end = tx_time_get() + SLICE_RUN_TICKS;
  tx_semaphore_put(&sl_go);
  tx_semaphore_get(&sl_done, 5000); tx_semaphore_get(&sl_done, 5000);
  for (int w = 0; w < 2; w++) {
    ULONG n = sl_nj[w]; ULONG tmp[MAXJ];
    for (ULONG i = 0; i < n; i++) tmp[i] = sl_jump[w][i];
    sort_u32((uint32_t *)tmp, n);
    SAY("SLICE t%d count=%lu ticks_seen=%lu jumps=%lu jump_min=%lu jump_median=%lu jump_max=%lu\n", w, sl_count[w], sl_ticks[w], n,
        n ? tmp[0] : 0, n ? tmp[n / 2] : 0, n ? tmp[n - 1] : 0);
  }
}

static void cmd_csw(void) {
  tx_semaphore_put(&csw_go);
  UINT s = tx_semaphore_get(&csw_done, 5000);
  uint32_t srt[CSW_BATCHES]; memcpy(srt, csw_cycles, sizeof srt); sort_u32(srt, CSW_BATCHES);
  uint64_t sum = 0; for (int i = 0; i < CSW_BATCHES; i++) sum += csw_cycles[i];
  /* one iteration = two switches (A to B and B to A) */
  SAY("CSW ok=%d switches=%d min_cycles=%lu median_cycles=%lu mean_cycles=%lu max_cycles=%lu (per switch, times 1000)\n", s == TX_SUCCESS,
      CSW_BATCHES * CSW_PER_BATCH * 2, (unsigned long)(srt[0]), (unsigned long)(srt[CSW_BATCHES / 2]), (unsigned long)(sum / CSW_BATCHES), (unsigned long)(srt[CSW_BATCHES - 1]));
}

static void cmd_csw2(void) {
  tx_semaphore_put(&pp_go);
  UINT s = tx_semaphore_get(&pp_done, 5000);
  uint32_t srt[CSW_BATCHES]; memcpy(srt, pp_cycles, sizeof srt); sort_u32(srt, CSW_BATCHES);
  uint64_t sum = 0; for (int i = 0; i < CSW_BATCHES; i++) sum += pp_cycles[i];
  SAY("CSW2 ok=%d switches=%d min_cycles=%lu median_cycles=%lu mean_cycles=%lu max_cycles=%lu (per switch, times 1000)\n", s == TX_SUCCESS,
      CSW_BATCHES * CSW_PER_BATCH * 2, (unsigned long)(srt[0]), (unsigned long)(srt[CSW_BATCHES / 2]), (unsigned long)(sum / CSW_BATCHES), (unsigned long)(srt[CSW_BATCHES - 1]));
}

static void cmd_lat(void) {
  if (lat_run) { SAY("LAT already running\n"); return; }
  lat_posted = 0; lat_taken = 0; lat_run = 1;
  TimerP_Params tp; TimerP_Params_init(&tp);               /* QS may have changed TIMER10's period */
  tp.inputPreScaler = 1; tp.inputClkHz = TIMER_HZ; tp.enableOverflowInt = 1; tp.periodInUsec = 0; tp.periodInNsec = LAT_PERIOD_NS;
  TimerP_stop(TIMER10_BASE); TimerP_setup(TIMER10_BASE, &tp);
  TimerP_start(TIMER10_BASE);
  SAY("LAT started\n");
}
static void cmd_latr(void) {
  if (lat_run || lat_taken < LAT_EVENTS) { SAY("LATR running posted=%lu taken=%lu\n", lat_posted, lat_taken); return; }
  lat_report("to_isr_cycles", lat_to_isr, LAT_EVENTS);
  lat_report("isr_to_thread_cycles", lat_isr_thr, LAT_EVENTS);
  lat_report("total_cycles", lat_total, LAT_EVENTS);
  SAY("LATR END\n");
}

static void cmd_qs(void) {
  if (lat_run || qs_mode) { SAY("QS busy\n"); return; }
  memset(qs_hist_raw, 0, sizeof qs_hist_raw); memset(qs_hist_q, 0, sizeof qs_hist_q); memset(qs_e, 0, sizeof qs_e); memset(qs_d, 0, sizeof qs_d);
  qs_raw_out = 0; qs_bad = 0; qs_badcount = 0; qs_n = 0; qs_min_raw = 0x7fffffff; qs_max_raw = -0x7fffffff; memset(qs_first_bad, 0, sizeof qs_first_bad);
  TimerP_Params tp; TimerP_Params_init(&tp);
  tp.inputPreScaler = 1; tp.inputClkHz = TIMER_HZ; tp.enableOverflowInt = 1; tp.periodInUsec = 0; tp.periodInNsec = QS_PERIOD_NS;
  TimerP_stop(TIMER10_BASE);
  TimerP_setup(TIMER10_BASE, &tp);
  qs_mode = 1;
  TimerP_start(TIMER10_BASE);
  SAY("QS started samples=%lu period_ns=%lu\n", (unsigned long)QS_SAMPLES, (unsigned long)QS_PERIOD_NS);
}
static void cmd_qr(void) {
  if (qs_mode) { SAY("QR running n=%lu\n", qs_n); return; }
  SAY("QR n=%lu bad=%lu bad_count_mismatch=%lu raw_min=%ld raw_max=%ld raw_out=%lu\n", qs_n, qs_bad, qs_badcount, (long)qs_min_raw, (long)qs_max_raw, qs_raw_out);
  SAY("QR first_bad m1=%lu m2=%lu q=%lu front=%lu last=%lu\n", qs_first_bad[0], qs_first_bad[1], qs_first_bad[2], qs_first_bad[3], qs_first_bad[4]);
  SAY("QR e_nonempty e1e2=00:%lu 01:%lu 10:%lu 11:%lu | empty d=-1:%lu 0:%lu 1:%lu\n", qs_e[0], qs_e[1], qs_e[2], qs_e[3], qs_d[0], qs_d[1], qs_d[2]);
  for (int i = 0; i < 110; i++) if (qs_hist_raw[i]) SAY("QH raw %d %lu\n", i - 3, qs_hist_raw[i]);
  for (int i = 0; i <= 100; i++) if (qs_hist_q[i]) SAY("QH q %d %lu\n", i, qs_hist_q[i]);
  SAY("QR END\n");
}

static void cmd_tmr(void) {
  SAY("TMR n=%lu period_ticks=%d mean_cycles=%lu min_cycles=%lu max_cycles=%lu\n", cb_n, CB_PERIOD_TICKS,
      cb_n > 1 ? (unsigned long)(cb_sum / (cb_n - 1)) : 0ul, (unsigned long)cb_min, (unsigned long)cb_max);
}

static void cmd_diag(void) {
  SAY("DIAG t9 tclr=%lx tcrr=%lx tldr=%lx raw=%lx | t10 tclr=%lx tcrr=%lx tldr=%lx raw=%lx | tick_isr=%lu ticks=%lu pmu=%lu\n",
      (unsigned long)T_TCLR(TIMER9_BASE), (unsigned long)T_TCRR(TIMER9_BASE), (unsigned long)T_TLDR(TIMER9_BASE), (unsigned long)T_RAW(TIMER9_BASE),
      (unsigned long)T_TCLR(TIMER10_BASE), (unsigned long)T_TCRR(TIMER10_BASE), (unsigned long)T_TLDR(TIMER10_BASE), (unsigned long)T_RAW(TIMER10_BASE),
      (unsigned long)tick_isr_count, (unsigned long)tx_time_get(), (unsigned long)pmu());
}

static void console_entry(ULONG in) {
  (void)in;
  char line[48]; int n = 0;
  SAY("\nTHREADX %lu.%lu.%lu READY tick_hz=%lu\n", (unsigned long)THREADX_MAJOR_VERSION, (unsigned long)THREADX_MINOR_VERSION,
      (unsigned long)THREADX_PATCH_VERSION, (unsigned long)TX_TIMER_TICKS_PER_SECOND);
  for (;;) {
    int c = uart_get();
    if (c < 0) {
      tx_thread_sleep(1); continue; }
    if (c == '\r' || c == '\n') {
      if (n == 0) continue;
      line[n] = 0; n = 0;
      if (!strcmp(line, "STAT")) cmd_stat();
      else if (!strcmp(line, "STK")) cmd_stk();
      else if (!strcmp(line, "PI1")) cmd_pi(1);
      else if (!strcmp(line, "PI0")) cmd_pi(0);
      else if (!strcmp(line, "SLICE")) cmd_slice();
      else if (!strcmp(line, "CSW")) cmd_csw();
      else if (!strcmp(line, "CSW2")) cmd_csw2();
      else if (!strcmp(line, "LAT")) cmd_lat();
      else if (!strcmp(line, "LATR")) cmd_latr();
      else if (!strcmp(line, "TMR")) cmd_tmr();
      else if (!strcmp(line, "QS")) cmd_qs();
      else if (!strcmp(line, "QR")) cmd_qr();
      else if (!strcmp(line, "DIAG")) cmd_diag();
      else SAY("ERR unknown command\n");
      continue;
    }
    if (n < (int)sizeof line - 1) line[n++] = (char)c;
  }
}

/* ---- ThreadX application definition: the sample first, then the test objects ---- */
void tx_application_define(void *first_unused_memory) {
  sample_application_define(first_unused_memory);
  tx_semaphore_create(&lat_sem, "lat sem", 0);
  tx_semaphore_create(&csw_go, "csw go", 0); tx_semaphore_create(&csw_go_b, "csw go b", 0); tx_semaphore_create(&csw_done, "csw done", 0);
  tx_semaphore_create(&pi_go_l, "pi go l", 0); tx_semaphore_create(&pi_go_h, "pi go h", 0); tx_semaphore_create(&pi_go_m, "pi go m", 0);
  tx_semaphore_create(&pi_done, "pi done", 0);
  tx_semaphore_create(&pp_go, "pp go", 0); tx_semaphore_create(&pp_ping_sem, "pp ping", 0); tx_semaphore_create(&pp_pong_sem, "pp pong", 0); tx_semaphore_create(&pp_done, "pp done", 0);
  tx_semaphore_create(&sl_go, "slice go", 0); tx_semaphore_create(&sl_done, "slice done", 0);
  tx_mutex_create(&pi_mtx_inh, "pi mutex inherit", TX_INHERIT);
  tx_mutex_create(&pi_mtx_no, "pi mutex plain", TX_NO_INHERIT);
  tx_thread_create(&th_lat, "latency", lat_entry, 0, stk_lat, sizeof stk_lat, PRIO_LAT, PRIO_LAT, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_csw_a, "cswitch a", csw_a_entry, 0, stk_csw_a, sizeof stk_csw_a, PRIO_CSW, PRIO_CSW, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_csw_b, "cswitch b", csw_b_entry, 0, stk_csw_b, sizeof stk_csw_b, PRIO_CSW, PRIO_CSW, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_pp_pong, "pingpong pong", pp_pong_entry, 0, stk_pp_pong, sizeof stk_pp_pong, PRIO_CSW, PRIO_CSW, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_pp_ping, "pingpong ping", pp_ping_entry, 0, stk_pp_ping, sizeof stk_pp_ping, PRIO_CSW + 1, PRIO_CSW + 1, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_pi_h, "pi high", pi_h_entry, 0, stk_pi_h, sizeof stk_pi_h, PRIO_PI_H, PRIO_PI_H, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_pi_m, "pi medium", pi_m_entry, 0, stk_pi_m, sizeof stk_pi_m, PRIO_PI_M, PRIO_PI_M, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_pi_l, "pi low", pi_l_entry, 0, stk_pi_l, sizeof stk_pi_l, PRIO_PI_L, PRIO_PI_L, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_thread_create(&th_sl_a, "slice a", sl_a_entry, 0, stk_sl_a, sizeof stk_sl_a, PRIO_SLICE, PRIO_SLICE, SLICE_TICKS, TX_AUTO_START);
  tx_thread_create(&th_sl_b, "slice b", sl_b_entry, 0, stk_sl_b, sizeof stk_sl_b, PRIO_SLICE, PRIO_SLICE, SLICE_TICKS, TX_AUTO_START);
  tx_thread_create(&th_console, "console", console_entry, 0, stk_console, sizeof stk_console, PRIO_CONSOLE, PRIO_CONSOLE, TX_NO_TIME_SLICE, TX_AUTO_START);
  tx_timer_create(&cb_timer, "callback", cb_fn, 0, CB_PERIOD_TICKS, CB_PERIOD_TICKS, TX_AUTO_ACTIVATE);
}

extern void frl_kernel_start(void);

int main(void) {
  System_init();
  Board_init();
  Drivers_open();
  Board_driversOpen();
  pmu_init();
  for (uint8_t *p = __IRQ_STACK_START; p < __IRQ_STACK_END - 64; p++) *p = 0xA5;   /* for the IRQ stack high-water mark */
  hw_timers_init();
  (void)HwiP_disable();
  vim_use_threadx_entry();
  say("\nTHREADX boot: starting kernel\n");
  frl_kernel_start();                                           /* does not return */
  for (;;) { }
}
