/*
 * Stage 1: ChibiOS/RT 21.11.5 on the LP-AM13E230. Runs ChibiOS's own RT test suite (test/rt) once after power-up and prints its report on the
 * UC4 console (115200 baud) through a polled UART stream. The byte 'R' on the console makes the chip reset itself (the probe's reset line
 * does not restart this chip), which starts a new run.
 * This file is written for this port (Apache-2.0 header style of the ChibiOS demos).
 */
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "rt_test_root.h"
#include "device.h"
#include "ti_sdk_dl_config.h"

/* ---- main thread stack ------------------------------------------------------------------------------------------------------------ */
/* TI's start-up code enters main() on the main stack (MSP). ChibiOS wants threads, main included, on the process stack (PSP) and keeps
   MSP for interrupts, so main() switches to this array first and then calls ch_main() on it. */
#define PROCESS_STACK_SIZE 4096U
#define PSS_STR "4096"
uint8_t ch_process_stack[PROCESS_STACK_SIZE] __attribute__((aligned(8)));

int ch_main(void);

__attribute__((naked)) int main(void) {
  __asm volatile(
      "ldr   r0, =ch_process_stack + " PSS_STR "\n"
      "msr   psp, r0                    \n"
      "movs  r0, #2                     \n"
      "msr   control, r0                \n"   /* SPSEL = 1: thread mode uses PSP */
      "isb                              \n"
      "b     ch_main                    \n"
      );
}

/* ---- polled console stream -------------------------------------------------------------------------------------------------------- */
static size_t con_write(void *ip, const uint8_t *bp, size_t n) {
  size_t i;
  (void)ip;
  for (i = 0; i < n; i++) {
    while (DL_UART_isTXFIFOFull(UART_0_INST)) {}
    DL_UART_transmitData(UART_0_INST, bp[i]);
  }
  return n;
}
static size_t con_read(void *ip, uint8_t *bp, size_t n) {
  size_t i = 0;
  (void)ip;
  while (i < n && !DL_UART_isRXFIFOEmpty(UART_0_INST)) bp[i++] = DL_UART_receiveData(UART_0_INST);
  return i;
}
static msg_t con_put(void *ip, uint8_t b) { return con_write(ip, &b, 1) == 1 ? MSG_OK : MSG_RESET; }
static msg_t con_get(void *ip) { uint8_t b; return con_read(ip, &b, 1) == 1 ? (msg_t)b : MSG_TIMEOUT; }

static const struct BaseSequentialStreamVMT con_vmt = { 0, con_write, con_read, con_put, con_get };
static BaseSequentialStream con = { &con_vmt };

/* Cycle counts per iteration (DWT cycle counter, 10,000 iterations, interrupts on) of the operations the semaphore and mutex benchmarks repeat. */
static void micro(void) {
  static semaphore_t sem; static mutex_t mtx;
  uint32_t t0, i, c_empty, c_base, c_sem, c_mtx;
  chSemObjectInit(&sem, 1); chMtxObjectInit(&mtx);
  t0 = DWT->CYCCNT; for (i = 0; i < 10000U; i++) { __asm volatile("" ::: "memory"); } c_empty = DWT->CYCCNT - t0;
  t0 = DWT->CYCCNT; for (i = 0; i < 10000U; i++) { __set_BASEPRI(0x20U); __set_BASEPRI(0U); } c_base = DWT->CYCCNT - t0;
  t0 = DWT->CYCCNT; for (i = 0; i < 10000U; i++) { chSemWait(&sem); chSemSignal(&sem); } c_sem = DWT->CYCCNT - t0;
  t0 = DWT->CYCCNT; for (i = 0; i < 10000U; i++) { chMtxLock(&mtx); chMtxUnlock(&mtx); } c_mtx = DWT->CYCCNT - t0;
  chprintf(&con, "MICRO cycles_per_iteration x100: empty_loop=%u basepri_set_pair=%u sem_wait_signal=%u mutex_lock_unlock=%u\r\n",
           (unsigned)(c_empty / 100U), (unsigned)(c_base / 100U), (unsigned)(c_sem / 100U), (unsigned)(c_mtx / 100U));
}

int ch_main(void) {
  bool failed;

  __disable_irq();                 /* the start-up code leaves interrupts on; the kernel enables them in chSysInit() */
  Device_Init();
  SYSCFG_DL_init();                /* 200 MHz clock, UC4 console, LED pin */
  halInit();                       /* starts SysTick; its interrupt waits for chSysInit() */
  chSysInit();

  chprintf(&con, "\r\n\r\nCHIBIOS BOOT kernel=%s hal=%s cpu_hz=%u tick_hz=%u\r\n",
           CH_KERNEL_VERSION, CH_HAL_VERSION, (unsigned)AM13_CPUCLK_HZ, (unsigned)CH_CFG_ST_FREQUENCY);
  if ((unsigned)AM13_CPUCLK_HZ != (unsigned)CPUCLK_FREQ_HZ) chprintf(&con, "CHIBIOS CLOCK MISMATCH sysconfig=%u\r\n", (unsigned)CPUCLK_FREQ_HZ);

  failed = test_execute(&con, &rt_test_suite);
  micro();
  chprintf(&con, "CHIBIOS RT SUITE DONE failed=%d\r\n", failed ? 1 : 0);

  {
    systime_t last = chVTGetSystemTimeX();
    while (true) {
      uint8_t b;
      if (con_read(NULL, &b, 1) == 1 && b == 'R') {
        chprintf(&con, "REBOOT\r\n");
        DL_Common_delayCycles(20000000);   /* 100 ms at 200 MHz: lets the console drain */
        NVIC_SystemReset();
      }
      if (chVTTimeElapsedSinceX(last) >= TIME_S2I(10)) {   /* one line per 10 s of kernel time, for the clock comparison with the Mac */
        last += TIME_S2I(10);
        chprintf(&con, "IDLE ticks=%u\r\n", (unsigned)chVTGetSystemTimeX());
      }
      chThdSleepMilliseconds(10);
    }
  }
}
