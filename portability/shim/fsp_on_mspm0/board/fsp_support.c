/* What the FSP Configurator's main.c and the SEGGER RTT library give an example, written for the LP-MSPM0G3507. */
#include "fr_fsp_mspm0.h"
#include "SEGGER_RTT/SEGGER_RTT.h"

char g_fr_rtt_up[1024]; volatile unsigned g_fr_rtt_wr;
/* -DFR_RTT_TO_UART0 also sends the text to the backchannel, for examples that do not use the UART themselves */
unsigned SEGGER_RTT_Write(unsigned i, const void *p, unsigned n) {
  (void)i;
  for (unsigned k = 0; k < n; k++) {
    g_fr_rtt_up[g_fr_rtt_wr++ % sizeof g_fr_rtt_up] = ((const char *)p)[k];
#ifdef FR_RTT_TO_UART0
    fr_uart0_put((uint8_t)((const char *)p)[k]);
#endif
  }
  return n;
}
int SEGGER_RTT_printf(unsigned i, const char *f, ...) {
  char b[160]; va_list ap; va_start(ap, f); int n = vsnprintf(b, sizeof b, f, ap); va_end(ap);
  if (n > (int)sizeof b - 1) n = (int)sizeof b - 1; if (n > 0) SEGGER_RTT_Write(i, b, (unsigned)n); return n;
}
unsigned SEGGER_RTT_Read(unsigned i, void *p, unsigned n) { (void)i; (void)p; (void)n; return 0; }   /* no host-to-target RTT channel */
int SEGGER_RTT_HasKey(void) { return 0; }

/* ra_gen/main.c: the BSP start-up calls R_BSP_WarmStart at the start of reset, after the C runtime, then hal_entry */
int main(void) {
  fr_core_init();
#ifdef FR_RTT_TO_UART0
  { fr_uart_cfg_t c = { .baud = 115200u }; fr_uart0_init(&c); }
#endif
  R_BSP_WarmStart(BSP_WARM_START_RESET);
  R_BSP_WarmStart(BSP_WARM_START_POST_C);
  hal_entry();
  for (;;) { }
}
