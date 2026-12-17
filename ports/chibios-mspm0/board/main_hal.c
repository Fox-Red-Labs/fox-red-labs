/*
 * Stage 2: the HAL port skeleton (TI/MSPM0: PAL on the GPIO modules, SERIAL on UC0 with interrupts) on the LP-MSPM0G5187.
 *  1. PAL checks: the LED pad (PA24) is driven high, low and toggled; the level read back through the pad and the output latch must agree.
 *  2. SERIAL echo: every byte the host sends is written back through the interrupt-driven driver. The host sends 0..252 patterns; the bytes
 *     0xFD (print statistics), 0xFE (run the RT test suite over SERIAL) and 0xFF (reset) are commands.
 *  3. The RT test suite of ChibiOS runs with its report going out through SD1 (interrupts, queues), as in the ChibiOS demos.
 * This file is written for this port (Apache-2.0 header style of the ChibiOS demos).
 */
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "rt_test_root.h"
#include <ti/driverlib/driverlib.h>
#include "ti_msp_dl_config.h"

#define PROCESS_STACK_SIZE 2048U
#define PSS_STR "2048"
uint8_t ch_process_stack[PROCESS_STACK_SIZE] __attribute__((aligned(8)));

int ch_main(void);

/* TI's start-up code enters main() on the main stack; see board/main_rt.c. */
__attribute__((naked)) int main(void) {
  __asm volatile(
      "ldr   r0, =ch_process_stack + " PSS_STR "\n"
      "msr   psp, r0                    \n"
      "movs  r0, #2                     \n"
      "msr   control, r0                \n"
      "isb                              \n"
      "b     ch_main                    \n"
      );
}

static unsigned checks, failed, settle_max;
/* The input path of a pad follows a write to its output after a few clock cycles. Polls (bounded) until the pad reads `level`; returns the polls used,
   or 0xFFFFFFFF after 20,000 polls. The largest count seen is reported. */
static uint32_t settle(uint32_t level) {
  uint32_t n = 0;
  while (palReadLine(LINE_LED_GREEN) != level) { if (++n > 20000U) return 0xFFFFFFFFU; }
  if (n > settle_max) settle_max = n;
  return n;
}
#define CHECK(c, what) do { checks++; if (!(c)) { failed++; chprintf(out, "PAL FAIL %s\r\n", what); } } while (0)

static void pal_checks(BaseSequentialStream *out) {
  unsigned i;

  palSetLineMode(LINE_LED_GREEN, PAL_MODE_OUTPUT_PUSHPULL);
  for (i = 0; i < 4; i++) {
    palSetLine(LINE_LED_GREEN); settle(PAL_HIGH);
    CHECK(palReadLine(LINE_LED_GREEN) == PAL_HIGH, "pad high after set");
    CHECK(palReadLatch(IOPORT1) & (1U << 24), "latch high after set");
    palClearLine(LINE_LED_GREEN); settle(PAL_LOW);
    CHECK(palReadLine(LINE_LED_GREEN) == PAL_LOW, "pad low after clear");
    CHECK((palReadLatch(IOPORT1) & (1U << 24)) == 0U, "latch low after clear");
    palToggleLine(LINE_LED_GREEN); settle(PAL_HIGH);
    CHECK(palReadLine(LINE_LED_GREEN) == PAL_HIGH, "pad high after toggle");
    palWriteLine(LINE_LED_GREEN, PAL_LOW); settle(PAL_LOW);
    CHECK(palReadLine(LINE_LED_GREEN) == PAL_LOW, "pad low after write");
    palWriteLine(LINE_LED_GREEN, PAL_HIGH); settle(PAL_HIGH);
    CHECK(palReadLine(LINE_LED_GREEN) == PAL_HIGH, "pad high after write");
  }
  /* The group calls, on the one pad that is surely free to drive: the LED pad as a one-bit group at offset 5 of the port. */
  for (i = 0; i < 4; i++) {
    palWriteGroup(IOPORT1, 1U, 24U, i & 1U); settle(i & 1U);
    CHECK(palReadGroup(IOPORT1, 1U, 24U) == (i & 1U), "group write and read");
    CHECK(((palReadLatch(IOPORT1) >> 24) & 1U) == (i & 1U), "group latch");
  }
  palClearLine(LINE_LED_GREEN);
  chprintf(out, "PAL CHECKS total=%u failed=%u pad_settle_max_polls=%u\r\n", checks, failed, settle_max);
}

static const SerialConfig sdcfg = { 115200 };
static event_listener_t errlist;   /* collects the line error flags of SD1 (overrun, framing, parity, noise, break) */

int ch_main(void) {
  static uint8_t buf[64];
  unsigned long rx = 0;
  BaseSequentialStream *out = (BaseSequentialStream *)&SD1;

  __disable_irq();
  SYSCFG_DL_init();
  halInit();
  chSysInit();
  sdStart(&SD1, &sdcfg);
  chEvtRegisterMaskWithFlags(&SD1.event, &errlist, EVENT_MASK(0), SD_OVERRUN_ERROR | SD_FRAMING_ERROR | SD_PARITY_ERROR | SD_NOISE_ERROR | SD_BREAK_DETECTED | SD_QUEUE_FULL_ERROR);

  chprintf(out, "\r\n\r\nCHIBIOS HAL BOOT kernel=%s hal=%s cpu_hz=%u tick_hz=%u serial=interrupt+queue(%u)\r\n",
           CH_KERNEL_VERSION, CH_HAL_VERSION, (unsigned)MSPM0_CPUCLK_HZ, (unsigned)CH_CFG_ST_FREQUENCY, (unsigned)SERIAL_BUFFERS_SIZE);
  pal_checks(out);
  chprintf(out, "ECHO READY\r\n");

  while (true) {
    size_t n = sdReadTimeout(&SD1, buf, sizeof buf, TIME_MS2I(100));
    size_t i, m = 0;
    for (i = 0; i < n; i++) {
      uint8_t b = buf[i];
      if (b == 0xFF) {
        chprintf(out, "REBOOT\r\n");
        chThdSleepMilliseconds(100);
        NVIC_SystemReset();
      }
      else if (b == 0xFE) {
        bool f;
        if (m) { sdWrite(&SD1, buf, m); m = 0; }
        f = test_execute(out, &rt_test_suite);
        chprintf(out, "STAGE2 SUITE DONE failed=%d\r\n", f ? 1 : 0);
      }
      else if (b == 0xFD) {
        if (m) { sdWrite(&SD1, buf, m); m = 0; }
        chprintf(out, "ECHO STATS rx=%lu flags=0x%x\r\n", rx, (unsigned)chEvtGetAndClearFlags(&errlist));
      }
      else {
        buf[m++] = b; rx++;
      }
    }
    if (m) sdWrite(&SD1, buf, m);
  }
}
