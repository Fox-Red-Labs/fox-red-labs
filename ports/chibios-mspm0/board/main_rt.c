/*
 * Stage 1: ChibiOS/RT 21.11.5 on the LP-MSPM0G5187 (Cortex-M0+, 80 MHz). Runs ChibiOS's own RT test suite (test/rt) once after a reset and prints its
 * report on the backchannel UART UC0 (PA10 TX, PA11 RX, 115200 baud) through a polled stream, then prints one IDLE line per 10 s of kernel time.
 * Written for this port (Apache-2.0 header style of the ChibiOS demos).
 */
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "rt_test_root.h"
#include <ti/driverlib/driverlib.h>
#include "ti_msp_dl_config.h"

/* ---- main thread stack ------------------------------------------------------------------------------------------------------------ */
/* TI's start-up code enters main() on the main stack (MSP). ChibiOS wants threads, main included, on the process stack (PSP) and keeps
   MSP for interrupts, so main() switches to this array first and then calls ch_main() on it. */
#define PROCESS_STACK_SIZE 2048U
#define PSS_STR "2048"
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

int ch_main(void) {
  bool failed;

  __disable_irq();                 /* the start-up code leaves interrupts on; the kernel enables them in chSysInit() */
  SYSCFG_DL_init();                /* 80 MHz clock, UC0 console, LED pin */
  halInit();                       /* starts SysTick; its interrupt waits for chSysInit() */
  chSysInit();

  chprintf(&con, "\r\n\r\nCHIBIOS BOOT kernel=%s hal=%s cpu_hz=%u tick_hz=%u\r\n",
           CH_KERNEL_VERSION, CH_HAL_VERSION, (unsigned)MSPM0_CPUCLK_HZ, (unsigned)CH_CFG_ST_FREQUENCY);
  if ((unsigned)MSPM0_CPUCLK_HZ != (unsigned)CPUCLK_FREQ) chprintf(&con, "CHIBIOS CLOCK MISMATCH sysconfig=%u\r\n", (unsigned)CPUCLK_FREQ);

  failed = test_execute(&con, &rt_test_suite);
  chprintf(&con, "CHIBIOS RT SUITE DONE failed=%d\r\n", failed ? 1 : 0);

  {
    systime_t last = chVTGetSystemTimeX();
    while (true) {
      if (chVTTimeElapsedSinceX(last) >= TIME_S2I(10)) {   /* one line per 10 s of kernel time, for the clock comparison with the Mac */
        last += TIME_S2I(10);
        chprintf(&con, "IDLE ticks=%u\r\n", (unsigned)chVTGetSystemTimeX());
      }
      chThdSleepMilliseconds(10);
    }
  }
}
