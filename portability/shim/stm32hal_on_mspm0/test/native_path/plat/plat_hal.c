/* Platform on the layer: SysConfig's clock set-up, then ST's HAL_Init (tick, port power). */
#include "ti_msp_dl_config.h"
#include "../drv.h"
void plat_init(void) { SYSCFG_DL_init(); HAL_Init(); }
uint32_t plat_ms(void) { return HAL_GetTick(); }
void plat_delay_ms(uint32_t ms) { HAL_Delay(ms); }
