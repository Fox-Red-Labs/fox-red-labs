/* The part of the STM32duino HardwareTimer class that periodic-interrupt libraries use, on TIMA0 (the timer tone()
   uses too, so the two exclude each other, as tone and IRremote do on an Uno's Timer2). IRremote's receive timer
   reaches this through its STM32 branch (Arduino.h defines STM32F1xx for that reason). */
#ifndef HARDWARETIMER_H
#define HARDWARETIMER_H
#include <Arduino.h>
typedef struct { int unused; } TIM_TypeDef;
#define TIM2 ((TIM_TypeDef *)2)
#define TIM4 ((TIM_TypeDef *)4)
enum TimerFormat_t { TICK_FORMAT, MICROSEC_FORMAT, HERTZ_FORMAT };
typedef void (*callback_function_t)(void);
class HardwareTimer {
public:
  HardwareTimer(TIM_TypeDef *) {}
  void setOverflow(uint32_t value, TimerFormat_t format = TICK_FORMAT);   /* MICROSEC_FORMAT and HERTZ_FORMAT */
  void attachInterrupt(callback_function_t cb);
  void detachInterrupt();
  void resume();
  void pause();
private:
  uint32_t period_us_ = 1000;
};
#endif
