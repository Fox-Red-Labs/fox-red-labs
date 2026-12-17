/* The smallest ThreadX program, for the "kernel alone" size: one thread that sleeps 500 ms in a loop, no UART, no other object. */
#include "ti_msp_dl_config.h"
#include "tx_api.h"
static TX_THREAD t;
static ULONG stk[256 / 4];
static volatile unsigned beats;
static void entry(ULONG x) { (void) x; for (;;) { beats++; tx_thread_sleep(500); } }
void tx_application_define(void *m) { (void) m; tx_thread_create(&t, "t", entry, 0, stk, sizeof stk, 4, 4, TX_NO_TIME_SLICE, TX_AUTO_START); }
extern uint32_t __STACK_END;
int main(void) { SYSCFG_DL_init(); tx_kernel_enter(); for (;;) {} }
