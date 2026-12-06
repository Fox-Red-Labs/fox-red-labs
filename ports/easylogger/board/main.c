/* EasyLogger test image for the LP-MSPM0L1306: UART0 on PA8 (TX) and PA9 (RX), the probe's serial port with J16/J17 on XDS, 921,600 baud.
 * TIMG0 gives the 1 ms tick (interrupt); SysTick runs free as the cycle counter. LED1 is not used. */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "elog.h"
#include "../app/plat.h"

#ifndef STACK_BYTES
#define STACK_BYTES 1024
#endif
extern uint32_t __STACK_END;
volatile uint32_t g_ms;
extern void console_main(void);

const char plat_name[] = "mspm0l1306";
const uint32_t plat_cycle_mask = 0xFFFFFFu;
static void (*volatile tick_fn)(void);

void TIMER_MS_INST_IRQHandler(void)
{
    if (DL_Timer_getPendingInterrupt(TIMER_MS_INST) == DL_TIMER_IIDX_ZERO) {
        g_ms++;
        void (*f)(void) = tick_fn;
        if (f) f();
    }
}

void plat_init(void) {}
uint32_t plat_ms(void) { return g_ms; }
uint32_t plat_cycles(void) { return (0xFFFFFFu - SysTick->VAL) & 0xFFFFFFu; }
void plat_tick_hook(void (*fn)(void)) { tick_fn = fn; }
int plat_getc(void)
{
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {}
    return DL_UART_Main_receiveData(UART_0_INST);
}
uint32_t plat_stack_peak(uint32_t *total)
{
    const uint8_t *lo = (const uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES), *p = lo;
    while (p < (const uint8_t *)&__STACK_END && *p == 0xA5) p++;
    *total = STACK_BYTES;
    return (uint32_t)((const uint8_t *)&__STACK_END - p);
}

void plat_stack_reset(void)
{
    uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *)__get_MSP() - 64;
    while (lo < sp) *lo++ = 0xA5;
}

int main(void)
{
    { uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *)__get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    SYSCFG_DL_init();
    SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5;
    NVIC_EnableIRQ(TIMER_MS_INST_INT_IRQN);
    DL_Timer_startCounter(TIMER_MS_INST);
    console_main();
    for (;;) {}
}
