/* The HAL tick from a timer, for the LP-MSPM0C1104 (FR_TICK_TIMER, fr_small.h): SysTick's registers read zero there and do not stick. TIMG14 counts down
   from the bus clock / 1000 - 1 once a millisecond and its zero event calls HAL_IncTick. A program that defines HAL_InitTick itself (ST's HAL_TimeBase_TIM) replaces it. */
__weak HAL_StatusTypeDef HAL_InitTick(uint32_t p) {
  uwTickPrio = p;
  uint32_t per = FR_BUSCLK_HZ / (1000u / uwTickFreq);          /* uwTickFreq ms per tick */
  if (per > 0x10000u) return HAL_ERROR;                         /* TIMG14 is a 16-bit counter */
  DL_Timer_reset(FR_TICK_TIMER); DL_Timer_enablePower(FR_TICK_TIMER); delay_cycles(FR_PWREN_CYCLES);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0 };
  DL_Timer_setClockConfig(FR_TICK_TIMER, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = per - 1u, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(FR_TICK_TIMER, &tc);
  DL_Timer_clearInterruptStatus(FR_TICK_TIMER, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableInterrupt(FR_TICK_TIMER, DL_TIMER_INTERRUPT_ZERO_EVENT);
  NVIC_SetPriority(FR_TICK_TIMER_IRQn, p > 3u ? 3u : p);
  NVIC_EnableIRQ(FR_TICK_TIMER_IRQn);
  DL_Timer_enableClock(FR_TICK_TIMER);
  DL_Timer_startCounter(FR_TICK_TIMER);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DeInit(void) { DL_Timer_stopCounter(FR_TICK_TIMER); return HAL_OK; }
__weak void HAL_SuspendTick(void) { DL_Timer_disableInterrupt(FR_TICK_TIMER, DL_TIMER_INTERRUPT_ZERO_EVENT); }
__weak void HAL_ResumeTick(void) { DL_Timer_enableInterrupt(FR_TICK_TIMER, DL_TIMER_INTERRUPT_ZERO_EVENT); }
void TIMG14_IRQHandler(void) { if (DL_Timer_getPendingInterrupt(FR_TICK_TIMER) == DL_TIMER_IIDX_ZERO) HAL_IncTick(); }
