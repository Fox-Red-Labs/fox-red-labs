#include "HardwareTimer.h"
#include "pins.h"
extern "C" { void (*core_timer_cb)(void); }
void HardwareTimer::setOverflow(uint32_t value, TimerFormat_t format)
{
  if (format == MICROSEC_FORMAT) period_us_ = value;
  else if (format == HERTZ_FORMAT) period_us_ = value ? 1000000UL / value : 1000;
  else period_us_ = value;                    /* ticks are microseconds here: the timer runs at 1 MHz */
  if (period_us_ < 2) period_us_ = 2;
}
void HardwareTimer::attachInterrupt(callback_function_t cb) { core_timer_cb = cb; }
void HardwareTimer::detachInterrupt() { core_timer_cb = 0; }
void HardwareTimer::resume()
{
  static const DL_Timer_ClockConfig clk = { DL_TIMER_CLOCK_BUSCLK, DL_TIMER_CLOCK_DIVIDE_1, 31 };   /* 1 MHz */
  DL_Timer_TimerConfig cfg = {};
  cfg.period = period_us_ - 1;
  cfg.timerMode = DL_TIMER_TIMER_MODE_PERIODIC;
  cfg.startTimer = DL_TIMER_STOP;
  DL_Timer_reset(TIMA0);
  DL_Timer_enablePower(TIMA0);
  delay_cycles(32);
  DL_Timer_setClockConfig(TIMA0, (DL_Timer_ClockConfig *)&clk);
  DL_Timer_initTimerMode(TIMA0, &cfg);
  DL_Timer_clearInterruptStatus(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableInterrupt(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableClock(TIMA0);
  NVIC_EnableIRQ(TIMA0_INT_IRQn);
  DL_Timer_startCounter(TIMA0);
}
void HardwareTimer::pause() { DL_Timer_stopCounter(TIMA0); }
