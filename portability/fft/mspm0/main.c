/*
 * Bare-metal CMSIS-DSP benchmark on the LP-MSPM0L1306. Clock comes from the SysConfig file of a TI
 * SDK example (../coremark/syscfg32: 32 MHz; ../coremark/syscfg4: 4 MHz). Results stay in RAM.
 */
#include "ti_msp_dl_config.h"
#include "dsp_bench.h"

int main(void)
{
    SYSCFG_DL_init();
    dsp_result.cpuclk_hz = CPUCLK_FREQ;
    dsp_run_all();
    dsp_result.magic = 0xD59B0001u;
    while (1) {
        __WFI();
    }
}
