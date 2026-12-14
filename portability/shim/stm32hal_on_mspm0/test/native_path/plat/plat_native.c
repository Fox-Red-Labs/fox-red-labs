/* Platform without the layer: SysConfig's clock set-up and a SysTick of our own. */
#include "ti_msp_dl_config.h"
#include "../drv.h"
static volatile uint32_t now;
void plat_init(void) { SYSCFG_DL_init(); SysTick_Config(CPUCLK_FREQ / 1000u); }
uint32_t plat_ms(void) { return now; }
void plat_delay_ms(uint32_t ms) { uint32_t t0 = now; while ((uint32_t)(now - t0) < ms) { } }
void SysTick_Handler(void) { now++; }
