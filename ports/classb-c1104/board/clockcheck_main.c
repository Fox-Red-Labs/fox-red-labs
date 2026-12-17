/* SYSOSC against the Mac, and against the 32 kHz oscillator, in one image. TIMG14 counts down 47,999 to 0 on the CPU clock (2 ms at 24 MHz);
 * the main loop polls it and counts wraps, so cc_res holds a cycle count the host reads over SWD twice, timed by the Mac. Every 100th wrap the frequency
 * clock counter runs once (SYSOSC cycles in 32 periods of the 32 kHz oscillator), its sum and count are kept. */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#define LOAD 48000u
/* [0] wraps, [1] last counter value, [2] fcc sum, [3] wraps copy, [4] fcc count, [5] fcc last, [6] timer load as seen, [7] magic */
volatile uint32_t cc_res[8];
int main(void) {
  SYSCFG_DL_init();
  DL_Timer_startCounter(TIMER_0_INST);
  uint32_t last = DL_Timer_getTimerCount(TIMER_0_INST), wraps = 0, nfcc = 0, sum = 0;
  cc_res[6] = TIMER_0_INST_LOAD_VALUE; cc_res[7] = 0xC10C0001u;
  for (;;) {
    uint32_t c = DL_Timer_getTimerCount(TIMER_0_INST);
    if (c > last) {
      wraps++; cc_res[0] = wraps; cc_res[3] = wraps;
      if (wraps % 100u == 0u) { DL_SYSCTL_startFCC(); uint32_t g = 0; while (!DL_SYSCTL_isFCCDone() && ++g < 400000u) { }
        uint32_t f = DL_SYSCTL_readFCC(); sum += f; nfcc++; cc_res[2] = sum; cc_res[4] = nfcc; cc_res[5] = f; c = DL_Timer_getTimerCount(TIMER_0_INST); }
    }
    last = c; cc_res[1] = c;
  }
}
