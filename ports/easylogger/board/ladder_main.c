/* Smallest program that uses EasyLogger on this board: what a user's own application pays for the library. Used only for the size ladder. */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "elog.h"
#define LOG_TAG "app"
volatile uint32_t g_ms;
extern void pump_ladder(void);
void TIMER_MS_INST_IRQHandler(void) { g_ms++; }
int main(void)
{
    SYSCFG_DL_init();
    NVIC_EnableIRQ(TIMER_MS_INST_INT_IRQN);
    DL_Timer_startCounter(TIMER_MS_INST);
    elog_init();
    elog_set_fmt(ELOG_LVL_ASSERT, ELOG_FMT_ALL & ~ELOG_FMT_T_INFO & ~ELOG_FMT_P_INFO);
    elog_set_fmt(ELOG_LVL_ERROR, ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_TIME);
    elog_set_fmt(ELOG_LVL_WARN, ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_TIME);
    elog_set_fmt(ELOG_LVL_INFO, ELOG_FMT_LVL | ELOG_FMT_TAG | ELOG_FMT_TIME);
    elog_set_fmt(ELOG_LVL_DEBUG, ELOG_FMT_ALL & ~ELOG_FMT_TIME & ~ELOG_FMT_T_INFO & ~ELOG_FMT_P_INFO);
    elog_set_fmt(ELOG_LVL_VERBOSE, ELOG_FMT_ALL & ~ELOG_FMT_TIME & ~ELOG_FMT_T_INFO & ~ELOG_FMT_P_INFO);
    elog_start();
    for (uint32_t i = 0;; i++) {
        log_a("assert %u", (unsigned)i); log_e("error %u", (unsigned)i); log_w("warn %u", (unsigned)i);
        log_i("info %u", (unsigned)i); log_d("debug %u", (unsigned)i); log_v("verbose %u", (unsigned)i);
        elog_hexdump("buf", 16, (const void *)0x0, 32);
        pump_ladder();
    }
}
