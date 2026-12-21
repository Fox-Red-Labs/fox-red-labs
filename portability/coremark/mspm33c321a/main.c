/*
 * Bare-metal CoreMark on the LP-MSPM33C321A. Clock from the SysConfig file of a TI SDK example
 * for this board: syscfg32 = driverlib/empty (SYSOSC 32 MHz, no flash wait state at or under
 * 40 MHz, data sheet SLASFB6A), syscfg160 = driverlib/sysctl_mclk_syspll (SYSPLL 160 MHz, two
 * wait states). Results stay in RAM (cm_result, cm_log) for the debugger to read.
 */
#include "ti_msp_dl_config.h"
#include <stdint.h>

extern int coremark_main(void);
extern volatile uint64_t cm_ticks;

volatile struct {
	uint32_t magic;     /* 0xC0DE0001 when CoreMark has returned */
	uint32_t cpu_hz;
	uint32_t ticks_lo;  /* CPU cycles for the timed run */
	uint32_t ticks_hi;
} cm_result;

int main(void)
{
	SYSCFG_DL_init();
	cm_result.cpu_hz = CPU_HZ;
	coremark_main();
	cm_result.ticks_lo = (uint32_t)cm_ticks;
	cm_result.ticks_hi = (uint32_t)(cm_ticks >> 32);
	cm_result.magic = 0xC0DE0001u;
	while (1) {
		__WFI();
	}
}
