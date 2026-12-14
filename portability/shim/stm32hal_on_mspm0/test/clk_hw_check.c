/* Compile check for the chip side of the clock layer (stm32_clk_hw.inc) on every device it names. Build only, no board:
 *   test/clk_hw_check.sh   (one tiarmclang compile per device, object sizes printed) */
#include <stdint.h>
#include <string.h>
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#define FR_CPUCLK_BOOT_HZ_DEFAULT 32000000u
#include "../stm32_clk_hw.inc"
uint32_t chk_plan(uint32_t target, uint32_t *ulp, int *kind) { fr_hw_plan_t p; hw_plan(target, &p); *ulp = p.ulp; *kind = p.kind; return p.mclk; }
int chk_apply(uint32_t target) { fr_hw_plan_t p; hw_plan(target, &p); return hw_apply(&p); }
void chk_read(uint32_t *m, uint32_t *u) { hw_read(m, u); }
