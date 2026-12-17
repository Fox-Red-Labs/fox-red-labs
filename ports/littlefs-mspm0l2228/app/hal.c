// Board layer for the LP-MSPM0L2228: SysConfig sets the 32 MHz clock and UART0 (PA10 TX, PA11 RX, 115200); this file adds
// a microsecond timer on SysTick and the console write. No LED is driven.
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include "ti_msp_dl_config.h"
#include "hal.h"

static uint32_t cpu_hz = 32000000;
uint32_t hal_cpu_hz(void) { return cpu_hz; }

static volatile uint32_t tick_ms;
void SysTick_Handler(void) { tick_ms++; }
uint32_t hal_us(void) {
    uint32_t ms, val;
    do { ms = tick_ms; val = SysTick->VAL; } while (ms != tick_ms);
    return ms * 1000u + (SysTick->LOAD - val) / (cpu_hz / 1000000u);
}
void hal_delay_ms(uint32_t ms) { uint32_t s = tick_ms; while (tick_ms - s < ms) {} }
void hal_putc(int c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c); }
void hal_led(int on) { (void)on; }

void hal_init(void) {
    SYSCFG_DL_init();
    cpu_hz = CPUCLK_FREQ;
    SysTick->LOAD = cpu_hz / 1000 - 1;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}
