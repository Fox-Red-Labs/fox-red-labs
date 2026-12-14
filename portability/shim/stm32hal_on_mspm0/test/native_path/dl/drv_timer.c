/* Timer driver on DriverLib. A timer of its own, TIMA1: while the layer is linked it owns the vectors of TIMG0, TIMG6, TIMG7, TIMA0 (ST's timers)
   and TIMG8 (its low-power timer). -DNP_TIMER_ON_LAYER_VECTOR puts this driver on TIMG6 (ST's TIM2), -DNP_TIMER_ON_LPTIM on TIMG8, to show what that does. */
#include "ti_msp_dl_config.h"
#include "../drv.h"
#ifdef NP_TIMER_ON_LAYER_VECTOR
#define TMR TIMG6
#define TMR_IRQn TIMG6_INT_IRQn
#define TMR_Handler TIMG6_IRQHandler
#elif defined(NP_TIMER_ON_LPTIM)
#define TMR TIMG8
#define TMR_IRQn TIMG8_INT_IRQn
#define TMR_Handler TIMG8_IRQHandler
#else
#define TMR TIMA1
#define TMR_IRQn TIMA1_INT_IRQn
#define TMR_Handler TIMA1_IRQHandler
#endif
static volatile uint32_t ticks;
void timer_init(void) {
  DL_Timer_reset(TMR); DL_Timer_enablePower(TMR); delay_cycles(16);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 160 - 1 };
  DL_Timer_setClockConfig(TMR, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 200 - 1, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(TMR, &tc);
  DL_Timer_enableClock(TMR);
  DL_Timer_clearInterruptStatus(TMR, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableInterrupt(TMR, DL_TIMER_INTERRUPT_ZERO_EVENT);
  NVIC_SetPriority(TMR_IRQn, 1);
  NVIC_EnableIRQ(TMR_IRQn);
}
void timer_start(void) { DL_Timer_startCounter(TMR); }
void timer_stop(void) { DL_Timer_stopCounter(TMR); }
uint32_t timer_ticks(void) { return ticks; }
void TMR_Handler(void) { if (DL_Timer_getPendingInterrupt(TMR) == DL_TIMER_IIDX_ZERO) ticks++; }
